/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * rdfdiff.c - Raptor RDF diff tool
 *
 * Copyright (C) 2000-2008, David Beckett http://www.dajobe.org/
 * Copyright (C) 2000-2005, University of Bristol, UK http://www.bristol.ac.uk/
 * Copyright (C) 2005, Steve Shepard steveshep@gmail.com
 * 
 * This package is Free Software and part of Redland http://librdf.org/
 * 
 * It is licensed under the following three licenses as alternatives:
 *   1. GNU Lesser General Public License (LGPL) V2.1 or any newer version
 *   2. GNU General Public License (GPL) V2 or any newer version
 *   3. Apache License, V2.0 or any newer version
 * 
 * You may not use this file except in compliance with at least one of
 * the above three licenses.
 * 
 * See LICENSE.html or LICENSE.txt at the top of this package for the
 * complete terms and further detail along with the license texts for
 * the licenses in COPYING.LIB, COPYING and LICENSE-2.0.txt respectively.
 * 
 * 
 */


/*
 * How rdfdiff compares two RDF graphs
 *
 * A blank node label identifies a node only within one input. For example,
 * _:a in one file might correspond to _:x in the other. Each parser builds
 * a list of distinct ground triples (no blank nodes) and a list of blank
 * nodes. For each ground triple in "to", remove its match, if any, from
 * "from". The remaining entries in "from" are unique to that input.
 *
 * A blank subject keeps all its outgoing triples, including duplicates.
 * A blank object keeps one incoming triple as its owner. When choosing
 * between two owners with blank subjects, prefer the smaller predicate
 * URI. On a tie, or if either subject is named, keep the later triple.
 *
 * For each blank node in "to", try unused nodes in "from" until one
 * matches. At each pair, compare the outgoing triples in both directions,
 * ignoring blank labels. Then compare one incoming triple per node (the
 * owner). If both owners have blank subjects, follow those subjects (the
 * parents) and repeat. Two paths can end together at nodes with no owner
 * or at matching owners with named subjects.
 *
 * A path can also loop. Record each pair as mutual peers before moving
 * to the parents. For example, (a,x) -> (b,y) -> (a,x) closes the same
 * cycle in both inputs. In (a,x) -> (b,x), only x has repeated, so a
 * two-node cycle cannot match a self-loop. Walking iteratively takes
 * constant stack space. Clear the peers after every attempt. Only the
 * starting pair of a successful attempt is marked as matched.
 *
 * Limitations
 *
 * This heuristic ignores graph names. Reordering triples can change the
 * selected owner and make isomorphic graphs appear different. A discarded
 * owner with a blank subject remains in that subject's outgoing list.
 * A discarded owner with a named subject is lost entirely.
 *
 * Outgoing triples are compared as sets. Several arcs to different blank
 * objects can match the same triple, since only the object type is checked
 * for blanks. Peer assignments apply to one path at a time. The search
 * never checks that one mapping preserves every edge, so it can miss
 * differences in how nodes are connected.
 *
 * Ground triple searches can take quadratic time. For B blank nodes,
 * up to B * B candidate pairs can each require a walk of B nodes, plus
 * the cost of comparing outgoing lists at each step.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>

/* Raptor includes */
#include <raptor2.h>
#include <raptor_internal.h>

/* for access() and R_OK */
#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif
#ifdef WIN32
#include <io.h>
#endif

/* many places for getopt */
#ifdef HAVE_GETOPT_H
#include <getopt.h>
#else
#include <raptor_getopt.h>
#endif
#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

#if 0
#undef RAPTOR_DEBUG
#define RAPTOR_DEBUG 2
#endif

#ifndef RAPTOR_INTERNAL
#define RAPTOR_MALLOC(type, size)		(type)malloc(size)
#define RAPTOR_CALLOC(type, nmemb, size)	(type)calloc(nmemb, size)
#define RAPTOR_FREE(type, ptr)			free((void*)ptr)
#endif

#ifdef NEED_OPTIND_DECLARATION
extern int optind;
extern char *optarg;
#endif

#define MAX_ASCII_INT_SIZE 13
#define RDF_NAMESPACE_URI_LEN 43
#define ORDINAL_STRING_LEN (RDF_NAMESPACE_URI_LEN + MAX_ASCII_INT_SIZE + 1)

#define GETOPT_STRING "bhf:t:u:"

#ifdef HAVE_GETOPT_LONG
static const struct option long_options[] =
{
  /* name, has_arg, flag, val */
  {"brief"       , 0, 0, 'b'},
  {"help"        , 0, 0, 'h'},
  {"from-format" , 1, 0, 'f'},
  {"to-format"   , 1, 0, 't'},
  {"base-uri"    , 1, 0, 'u'},
  {NULL          , 0, 0, 0}
};
#endif

#ifdef HAVE_GETOPT_LONG
#define HELP_TEXT(short, long, description) "  -" short ", --" long "  " description
#define HELP_ARG(short, long) "--" #long
#define HELP_PAD "\n                          "
#else
#define HELP_TEXT(short, long, description) "  -" short "  " description
#define HELP_ARG(short, long) "-" #short
#define HELP_PAD "\n      "
#endif

/* Each link owns one statement reference. Release it when removing a
 * match from the ground list or freeing the remaining lists. */
typedef struct rdfdiff_link_s {
  struct rdfdiff_link_s *next;
  raptor_statement *statement;
} rdfdiff_link;

/* One entry per blank label in a file. For the triple _:a p _:b, the
 * outgoing list of a contains the triple. If selected as b's owner,
 * the same triple gives b a parent pointer to a. Each file owns its
 * nodes. Both parent (same file) and peer (other file) are borrowed. */
typedef struct rdfdiff_blank_s {
  struct rdfdiff_blank_s *next;
  raptor_world *world;
  char *blank_id;
  raptor_statement *owner;       /* selected incoming triple, or NULL */
  struct rdfdiff_blank_s *parent; /* blank subject of owner, if any */
  struct rdfdiff_blank_s *peer;   /* temporary pairing on the current path */
  rdfdiff_link *first;           /* outgoing triples with this subject */
  rdfdiff_link *last;            /* tail for appending during parsing */
  int matched;                   /* already paired by the outer search */
} rdfdiff_blank;

/* Each input owns its name, parser and lists. Both borrow the same world. */
typedef struct {
  raptor_world *world;
  char *name;
  raptor_parser *parser;
  raptor_uri *source_uri;       /* borrowed input URI for diagnostics */
  raptor_uri *base_uri;         /* borrowed base for relative references */
  rdfdiff_link *first;          /* ground triples still in the list */
  rdfdiff_link *last;           /* append position during parsing only */
  rdfdiff_blank *first_blank;   /* blank nodes in order of discovery */
  rdfdiff_blank *last_blank;    /* tail for appending new labels */
  int statement_count;
  int error_count;              /* parser and storage errors */
  int warning_count;
  int difference_count;
} rdfdiff_file;

static int brief = 0;
static char *program = NULL;
static const char * const title_string="Raptor RDF diff utility";
static int ignore_errors = 0;
static int ignore_warnings = 0;
static int emit_from_header = 1;
static int emit_to_header = 1;

static rdfdiff_file* from_file = NULL;
static rdfdiff_file*to_file = NULL;

static rdfdiff_file* rdfdiff_new_file(raptor_world* world, const unsigned char *name, const char *syntax);
static void rdfdiff_free_file(rdfdiff_file* file);

static rdfdiff_blank *rdfdiff_find_blank(rdfdiff_blank *first, char *blank_id);
static rdfdiff_blank *rdfdiff_new_blank(raptor_world *world, char *blank_id);
static void rdfdiff_free_blank(rdfdiff_blank *blank);

static int rdfdiff_blank_equals(rdfdiff_blank *b1, rdfdiff_blank *b2);

static void rdfdiff_log_handler(void *data, raptor_log_message *message);

static void rdfdiff_collect_statements(void *user_data, raptor_statement *statement);

int main(int argc, char *argv[]);


/* Compare optional literal strings, sorting NULL before any string. */
static int
safe_strcmp(const char *s1, const char *s2)
{
  if(s1 == NULL && s2 == NULL) {
    return 0;
  } else if(s1 == NULL && s2 != NULL) {
    return -1;
  } else if(s1 != NULL && s2 == NULL) {
    return 1;
  } else {
    return strcmp(s1, s2);
  }
  
}


/* Copy the input name and create its parser on the shared world.
 * Return NULL if setup fails. The caller installs the log handler
 * before parsing each input. */
static rdfdiff_file*
rdfdiff_new_file(raptor_world *world, const unsigned char *name, const char *syntax)
{
  rdfdiff_file* file = RAPTOR_CALLOC(rdfdiff_file*, 1, sizeof(*file));
  if(file) {
    size_t name_len = strlen((const char*)name);
    file->world = world;
    file->name = RAPTOR_MALLOC(char*, name_len + 1);
    if(!file->name) {
      rdfdiff_free_file(file);
      return(0);
    }
    memcpy(file->name, name, name_len + 1);
    
    file->parser = raptor_new_parser(world, syntax);
    if(!file->parser) {
      fprintf(stderr, "%s: Failed to create raptor parser type %s for %s\n",
              program, syntax, name);
      rdfdiff_free_file(file);
      return(0);
    }


  }
  
  return file;  
}


/* Release the parser, remaining ground triples and all blank nodes.
 * The caller owns the shared world. */
static void
rdfdiff_free_file(rdfdiff_file* file) 
{
  rdfdiff_link *cur, *next;
  rdfdiff_blank *cur1, *next1;
  
  if(file->name)
    RAPTOR_FREE(char*, file->name);

  if(file->parser)
    raptor_free_parser(file->parser);
  
  for(cur = file->first; cur; cur = next) {
    next = cur->next;

    raptor_free_statement(cur->statement);
    RAPTOR_FREE(rdfdiff_link, cur);
  }

  for(cur1 = file->first_blank; cur1; cur1 = next1) {
    next1 = cur1->next;

    rdfdiff_free_blank(cur1);
  }
  
  RAPTOR_FREE(rdfdiff_file, file);  
  
}


/* Allocate an unlinked blank node with a private copy of its local ID.
 * Return NULL on allocation failure. */
static rdfdiff_blank *
rdfdiff_new_blank(raptor_world* world, char *blank_id) 
{
  rdfdiff_blank *blank = RAPTOR_CALLOC(rdfdiff_blank*, 1, sizeof(*blank));

  if(blank) {
    size_t blank_id_len = strlen(blank_id);
    blank->world = world;
    blank->blank_id = RAPTOR_MALLOC(char*, blank_id_len + 1);
    if(!blank->blank_id) {
      rdfdiff_free_blank(blank);
      return NULL;
    }

    memcpy(blank->blank_id, blank_id, blank_id_len + 1);
  }
  
  return blank;
}


/* Release the label and statement references without following parent
 * or peer links, which may form cycles. */
static void
rdfdiff_free_blank(rdfdiff_blank *blank) 
{
  rdfdiff_link *cur, *next;

  if(blank->blank_id)
    RAPTOR_FREE(char*, blank->blank_id);

  if(blank->owner)
    raptor_free_statement(blank->owner);
  
  for(cur = blank->first; cur; cur = next) {
    next = cur->next;

    raptor_free_statement(cur->statement);
    RAPTOR_FREE(rdfdiff_link, cur);
  }

  RAPTOR_FREE(rdfdiff_blank, blank);
  
}


/* Return 1 for matching triples, 0 for a mismatch or a NULL statement.
 * Ignore graph names. Two blanks in the same position match regardless
 * of label. In particular, comparing blank objects does not follow
 * their outgoing arcs. */
static int
rdfdiff_statement_equals(raptor_world *world, const raptor_statement *s1, const raptor_statement *s2)
{
  int rv = 0;
  
  if(!s1 || !s2)
    return 0;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1
  fprintf(stderr, "(rdfdiff_statement_equals) Comparing ");
  raptor_statement_print_as_ntriples(s1, stderr);
  fprintf(stderr, " to ");
  raptor_statement_print_as_ntriples(s2, stderr);
#endif

  if(s1->subject->type != s2->subject->type) {
    rv = 0;
    goto done;
  }

  if(s1->subject->type == RAPTOR_TERM_TYPE_BLANK) {
    /* Both subjects are blank. Compare the predicates next. */
  } else {
    if(!raptor_uri_equals(s1->subject->value.uri,
                          s2->subject->value.uri)) {
      rv = 0;
      goto done;
    }
  }

  if(s1->predicate->type != s2->predicate->type) {
    rv = 0;
    goto done;
  }
  
  if(!raptor_uri_equals(s1->predicate->value.uri,
                        s2->predicate->value.uri)) {
    rv = 0;
    goto done;
  }
  
  if(s1->object->type != s2->object->type) {
    rv = 0;
    goto done;
  }
  
  if(s1->object->type == RAPTOR_TERM_TYPE_LITERAL) {
    int equal;
    
    equal= !safe_strcmp((char *)s1->object->value.literal.string,
                        (char *)s2->object->value.literal.string);

    if(equal) {
      if(s1->object->value.literal.language && s2->object->value.literal.language)
        equal = !strcmp((char *)s1->object->value.literal.language,
                        (char *)s2->object->value.literal.language);
      else if(s1->object->value.literal.language || s2->object->value.literal.language)
        equal = 0;
      else
        equal = 1;

      if(equal)
        equal = raptor_uri_equals(s1->object->value.literal.datatype, 
                                  s2->object->value.literal.datatype);
    }

    rv = equal;
    goto done;
  } else if(s1->object->type == RAPTOR_TERM_TYPE_BLANK) {
    /* Both objects are blank. Their labels are local to each file. */
  } else {
    if(!raptor_uri_equals(s1->object->value.uri,
                          s2->object->value.uri)) {
      rv = 0;
      goto done;
    }
  }

  rv = 1;
  done:

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1
  fprintf(stderr, " : %s\n", (rv ? "equal" : "not equal"));
#endif
  return rv;
}


/* Return true if every outgoing triple of b1 has a match in b2. Matches
 * are reusable. Check the reverse direction separately to catch extra
 * properties on b2. */
static int
rdfdiff_blank_contents_subset(const rdfdiff_blank *b1, const rdfdiff_blank *b2)
{
  rdfdiff_link *s1;

  for(s1 = b1->first; s1; s1 = s1->next) {
    rdfdiff_link *s2;

    for(s2 = b2->first; s2; s2 = s2->next)
      if(rdfdiff_statement_equals(b1->world, s1->statement, s2->statement))
        break;
    if(!s2)
      return 0;
  }
  return 1;
}


/* Compare two non-NULL nodes from different files with all peers clear.
 * Return 1 for a match and 0 otherwise. Clear all temporary pairings on
 * either outcome. Only main() reserves a match for the rest of the search. */
static int
rdfdiff_blank_equals(rdfdiff_blank *b1, rdfdiff_blank *b2)
{
  rdfdiff_blank *start = b1;
  int equal = 0;

  while(1) {
    /* Revisiting either node requires the original pairing on both sides. */
    if(b1->peer || b2->peer) {
      equal = (b1->peer == b2 && b2->peer == b1);
      break;
    }
    if(!rdfdiff_blank_contents_subset(b1, b2) ||
       !rdfdiff_blank_contents_subset(b2, b1))
      break;

    /* A node with no incoming arc can only match another such node. */
    if(!b1->owner || !b2->owner) {
      equal = (!b1->owner && !b2->owner);
      break;
    }
    if(!rdfdiff_statement_equals(b1->world, b1->owner, b2->owner))
      break;
    /* A named subject ends the path. Its URI was compared above. */
    if(!b1->parent || !b2->parent) {
      equal = (!b1->parent && !b2->parent);
      break;
    }

    b1->peer = b2;
    b2->peer = b1;
    b1 = b1->parent;
    b2 = b2->parent;
  }

  /* Only paired nodes have to be revisited, and each has a parent.
   * Clearing each pair as we go also stops this walk on a cycle. */
  for(b1 = start; b1->peer; b1 = b1->parent) {
    b1->peer->peer = NULL;
    b1->peer = NULL;
  }
  return equal;
}


/* Count parser diagnostics, print those enabled and abort the parser
 * on an error unless errors are being ignored. */
static void
rdfdiff_log_handler(void *data, raptor_log_message *message)
{
  rdfdiff_file* file = (rdfdiff_file*)data;
  raptor_locator *locator = message->locator;
  raptor_locator source;

  /* The parser uses the base URI in its locator. Show the actual input
   * without changing the parser's base or locations in other resources. */
  if(locator && locator->uri && file->base_uri &&
     raptor_uri_equals(locator->uri, file->base_uri)) {
    source = *locator;
    source.uri = file->source_uri;
    locator = &source;
  }

  switch(message->level) {
    case RAPTOR_LOG_LEVEL_FATAL:
    case RAPTOR_LOG_LEVEL_ERROR:
      if(!ignore_errors) {
        fprintf(stderr, "%s: Error - ", program);
        raptor_locator_print(locator, stderr);
        fprintf(stderr, " - %s\n", message->text);
        
        raptor_parser_parse_abort(file->parser);
      }
      
      file->error_count++;
      break;
      
    case RAPTOR_LOG_LEVEL_WARN:
      if(!ignore_warnings) {
        fprintf(stderr, "%s: Warning - ", program);
        raptor_locator_print(locator, stderr);
        fprintf(stderr, " - %s\n", message->text);
      }
      
      file->warning_count++;
      break;
      
    case RAPTOR_LOG_LEVEL_NONE:
    case RAPTOR_LOG_LEVEL_TRACE:
    case RAPTOR_LOG_LEVEL_DEBUG:
    case RAPTOR_LOG_LEVEL_INFO:

      fprintf(stderr, "%s: Unexpected %s message - ", program,
              raptor_log_level_get_label(message->level));
      raptor_locator_print(locator, stderr);
      fprintf(stderr, " - %s\n", message->text);
      break;
  }
  
}



/* Find a label in one input's blank node list or return NULL if absent. */
static rdfdiff_blank *
rdfdiff_find_blank(rdfdiff_blank *first, char *blank_id) 
{
  rdfdiff_blank *rv_blank = 0;
  rdfdiff_blank *cur = first;

  while(cur) {

    if(strcmp(cur->blank_id, blank_id) == 0) {
      rv_blank = cur;
      break;
    }

    cur = cur->next;
    
  }
  
  return rv_blank;
  
}


/* Find or create the file-owned entry shared by all occurrences of a
 * label. Return NULL on allocation failure. */
static rdfdiff_blank *
rdfdiff_lookup_blank(rdfdiff_file* file, char *blank_id) 
{
  rdfdiff_blank *rv_blank = rdfdiff_find_blank(file->first_blank, blank_id);
  
  if(!rv_blank) {
    rv_blank = rdfdiff_new_blank(file->world, blank_id);
    if(rv_blank) {

      if(!file->first_blank) {
        file->first_blank = rv_blank;
        file->last_blank = rv_blank;
      } else {
        file->last_blank->next = rv_blank;
        file->last_blank = rv_blank;
      }
    }    
  }

  return rv_blank;
  
}


/* Append an outgoing triple to its blank subject. Return the subject so
 * a blank object can use it as its parent, or NULL on allocation failure. */
static rdfdiff_blank*
rdfdiff_add_blank_statement(rdfdiff_file* file,
                            raptor_statement *statement)
{
  rdfdiff_blank *blank;
  rdfdiff_link *dlink;

  blank = rdfdiff_lookup_blank(file, (char *)statement->subject->value.blank.string);
  if(!blank)
    goto failed;

  dlink = RAPTOR_MALLOC(rdfdiff_link*, sizeof(*dlink));
  if(!dlink)
    goto failed;
  
  dlink->statement = raptor_statement_copy(statement);
  if(!dlink->statement) {
    RAPTOR_FREE(rdfdiff_link, dlink);
    goto failed;
  }
  
  dlink->next = NULL;
  if(!blank->first) {
    blank->first = dlink;
    blank->last = dlink;
  } else {
    blank->last->next = dlink;
    blank->last = dlink;
  }

  return blank;

failed:
  fprintf(stderr, "%s: Internal Error\n", program);
  return NULL;
}


/* Select an incoming triple for a blank object. Keep the owner statement
 * and its parent together so comparisons can follow the incoming arc
 * without looking up the subject by label at each step. Return 0 on success. */
static int
rdfdiff_add_blank_statement_owner(rdfdiff_file* file,
                                  raptor_statement *statement,
                                  rdfdiff_blank *parent)
{
  rdfdiff_blank *blank;
  raptor_statement *owner;

  blank = rdfdiff_lookup_blank(file,
                               (char*)statement->object->value.blank.string);
  if(!blank)
    goto failed;

  /* Between two blank subjects prefer the smaller predicate URI.
   * On a tie, or if either subject is named, the later triple wins. */
  if(parent && blank->parent &&
     raptor_term_compare(blank->owner->predicate, statement->predicate) < 0)
    return 0;

  /* Preserve the previous owner and parent together if copying fails. */
  owner = raptor_statement_copy(statement);
  if(!owner)
    goto failed;
  if(blank->owner)
    raptor_free_statement(blank->owner);
  blank->owner = owner;
  blank->parent = parent;

  return 0;

failed:
  fprintf(stderr, "%s: Internal Error\n", program);
  return 1;
}


/* Append a ground triple to the file's list. Return 0 on success. */
static int
rdfdiff_add_statement(rdfdiff_file* file, raptor_statement *statement) 
{
  int rv = 0;
  
  rdfdiff_link *dlink = RAPTOR_MALLOC(rdfdiff_link*, sizeof(*dlink));

  if(dlink) {

    dlink->statement = raptor_statement_copy(statement);

    if(dlink->statement) {
      
      dlink->next = NULL;

      if(!file->first) {
        file->first = dlink;
        file->last = dlink;
      } else {
        file->last->next = dlink;
        file->last = dlink;
      }
      
    } else {
      RAPTOR_FREE(rdfdiff_link, dlink);
      rv = 1;
    }
    
  } else {
    rv = 1;
  }

  if(rv != 0)
    fprintf(stderr, "%s: Internal Error\n", program);

  return rv;

}


/* Find a ground triple or return NULL. On a match, optionally supply
 * its predecessor so the caller can unlink it without a second search. */
static rdfdiff_link*
rdfdiff_statement_find(rdfdiff_file* file, const raptor_statement *statement,
                       rdfdiff_link** prev_p)
{
  rdfdiff_link* prev = NULL;
  rdfdiff_link* cur = file->first;
  
  while(cur) {
    if(rdfdiff_statement_equals(file->world, cur->statement, statement)) {
      if(prev_p)
        *prev_p=prev;
      return cur;
    }
    prev = cur;
    cur = cur->next;
  }

  return NULL;
}


/* Test for a duplicate in the ground triple list during parsing. */
static int
rdfdiff_statement_exists(rdfdiff_file* file, const raptor_statement *statement)
{
  rdfdiff_link* node;
  rdfdiff_link* prev = NULL;
  node = rdfdiff_statement_find(file, statement, &prev);
  return (node != NULL);
}


/* Parser callback for both inputs. Deduplicate only ground triples.
 * For a blank subject, append the triple to its outgoing list. For a
 * blank object, consider the triple as its owner, with a NULL parent
 * for a named subject. Apply both rules if both ends are blank.
 * If storage fails, count an error so that main() rejects the incomplete
 * input, and abort the parser. */
static void
rdfdiff_collect_statements(void *user_data, raptor_statement *statement)
{
  int rv = 0;
  rdfdiff_file* file = (rdfdiff_file*)user_data;

  if(rdfdiff_statement_exists(file, statement))
    return;
  
  file->statement_count++;

  if(statement->subject->type == RAPTOR_TERM_TYPE_BLANK ||
     statement->object->type  == RAPTOR_TERM_TYPE_BLANK) {

    rdfdiff_blank *parent = NULL;
    if(statement->subject->type == RAPTOR_TERM_TYPE_BLANK) {
      parent = rdfdiff_add_blank_statement(file, statement);
      if(!parent)
        rv = 1;
    }

    if(rv == 0 && statement->object->type == RAPTOR_TERM_TYPE_BLANK)
      rv = rdfdiff_add_blank_statement_owner(file, statement, parent);

  } else {
    rv = rdfdiff_add_statement(file, statement);
  }

  if(rv != 0) {
    file->error_count++;
    raptor_parser_parse_abort(file->parser);
  }
  
}



/* Parse both inputs, match ground triples and blank nodes, and report
 * differences. Exit 0 if no difference was detected, 2 for URI or
 * parser setup failure, and 1 for differences, help, usage errors,
 * world initialization failure or parse failure. */
int
main(int argc, char *argv[]) 
{
  raptor_world *world = NULL;
  unsigned char *from_string = NULL;
  unsigned char *to_string = NULL;
  raptor_uri *from_uri = NULL;
  raptor_uri *to_uri = NULL;
  raptor_uri *base_uri = NULL;
  const char *from_syntax = "rdfxml";
  const char *to_syntax = "rdfxml";
  int free_from_string = 0;
  int free_to_string = 0;
  int usage = 0;
  int help = 0;
  char *p;
  int rv = 0;
  rdfdiff_blank *b1;
  rdfdiff_link *cur;
  
  program = argv[0];
  if((p = strrchr(program, '/')))
    program = p+1;
  else if((p = strrchr(program, '\\')))
    program = p+1;
  argv[0] = program;

  world = raptor_new_world();
  if(!world)
    exit(1);
  rv = raptor_world_open(world);
  if(rv)
    exit(1);

  while(!usage && !help)
  {
    int c;
#ifdef HAVE_GETOPT_LONG
    int option_index = 0;

    c = getopt_long (argc, argv, GETOPT_STRING, long_options, &option_index);
#else
    c = getopt (argc, argv, GETOPT_STRING);
#endif
    if(c == -1)
      break;

    switch (c) {
      case 0:
      case '?': /* getopt() - unknown option */
        usage = 1;
        break;
        
      case 'b':
        brief = 1;
        break;

      case 'h':
        help = 1;
        break;

      case 'f':
        if(optarg)
          from_syntax = optarg;
        break;

      case 't':
        if(optarg)
          to_syntax = optarg;
        break;

      case 'u':
        if(optarg)
          base_uri = raptor_new_uri(world, (const unsigned char*)optarg);
        break;

    }
    
  }

  if(optind != argc-2 && !help && !usage) {
    usage = 2; /* Title and usage */
  }
  
  if(usage) {
    if(usage > 1) {
      fputs(title_string, stderr); putc(' ', stderr); fputs(raptor_version_string, stderr); putc('\n', stderr);
      fputs(raptor_short_copyright_string, stderr);
      fputc('\n', stderr);
    }
    fprintf(stderr, "Try `%s " HELP_ARG(h, help) "' for more information.\n",
                    program);
    rv = 1;
    goto exit;
  }

  if(help) {
    printf("Usage: %s [OPTIONS] <from URI> <to URI>\n", program);
    puts(title_string); putchar(' '); puts(raptor_version_string); putchar('\n');
    puts(raptor_short_copyright_string);
    puts("Find differences between two RDF files.");
    puts("\nOPTIONS:");
    puts(HELP_TEXT("h", "help                      ", "Print this help, then exit"));
    puts(HELP_TEXT("b", "brief                     ", "Report only whether files differ"));
    puts(HELP_TEXT("u BASE-URI", "base-uri BASE-URI  ", "Set the base URI for the files"));
    puts(HELP_TEXT("f FORMAT",   "from-format FORMAT ", "Format of <from URI> (default is rdfxml)"));
    puts(HELP_TEXT("t FORMAT",   "to-format FORMAT   ", "Format of <to URI> (default is rdfxml)"));
    rv = 1;
    goto exit;
  }

  from_string = (unsigned char *)argv[optind++];
  to_string = (unsigned char *)argv[optind];
  
  if(!access((const char *)from_string, R_OK)) {
    char *filename = (char *)from_string;
    from_string = raptor_uri_filename_to_uri_string(filename);
    if(!from_string) {
      fprintf(stderr, "%s: Failed to create URI for file %s.\n", program, filename);
      rv = 2;
      goto exit;
    }
    free_from_string = 1;
  }
  
  if(!access((const char *)to_string, R_OK)) {
    char *filename = (char *)to_string;
    to_string = raptor_uri_filename_to_uri_string(filename);
    if(!to_string) {
      fprintf(stderr, "%s: Failed to create URI for file %s.\n", program, filename);
      rv = 2;
      goto exit;
    }
    free_to_string = 1;
  }
  
  from_uri = raptor_new_uri(world, from_string);
  if(!from_uri) {
    fprintf(stderr, "%s: Failed to create URI for %s\n", program, from_string);
    rv = 2;
    goto exit;
  }
  
  to_uri = raptor_new_uri(world, to_string);
  if(!to_uri) {
    fprintf(stderr, "%s: Failed to create URI for %s\n", program, to_string);
    rv = 2;
    goto exit;
  }

  /* create and init "from" data structures */
  from_file = rdfdiff_new_file(world, from_string, from_syntax);
  if(!from_file) {
    rv = 2;
    goto exit;
  }
  
  /* create and init "to" data structures */
  to_file = rdfdiff_new_file(world, to_string, to_syntax);
  if(!to_file) {
    rv = 2;
    goto exit;
  }

  /* parse the files, binding the shared world log handler to each parser */
  from_file->source_uri = from_uri;
  from_file->base_uri = base_uri;
  raptor_world_set_log_handler(world, from_file, rdfdiff_log_handler);
  raptor_parser_set_statement_handler(from_file->parser, from_file,
                               rdfdiff_collect_statements);
  
  if(raptor_parser_parse_uri(from_file->parser, from_uri, base_uri) ||
     from_file->error_count > 0) {
    fprintf(stderr, "%s: Failed to parse URI %s as %s content\n", program, 
            from_string, from_syntax);
    rv = 1;
    goto exit;
  } else {

    /* Note intentional from_uri as base_uri */
    to_file->source_uri = to_uri;
    to_file->base_uri = base_uri ? base_uri : from_uri;
    raptor_world_set_log_handler(world, to_file, rdfdiff_log_handler);
    raptor_parser_set_statement_handler(to_file->parser, to_file,
                                 rdfdiff_collect_statements);
    if(raptor_parser_parse_uri(to_file->parser, to_uri, to_file->base_uri) ||
       to_file->error_count > 0) {
      fprintf(stderr, "%s: Failed to parse URI %s as %s content\n", program, 
              to_string, to_syntax);
      rv = 1;
      goto exit;
    }
  }


  /* Compare triples with no blank nodes */
  cur = to_file->first;
  while(cur) {
    rdfdiff_link* node;
    rdfdiff_link* prev;
    node = rdfdiff_statement_find(from_file, cur->statement, &prev);
    if(node) {
      /* exists in from file - remove it from the list */
      if(from_file->first == node) {
        from_file->first = node->next;
      } else {
        prev->next = node->next;
      }
      raptor_free_statement(node->statement);
      RAPTOR_FREE(rdfdiff_link, node);
    } else {
      if(!brief) {
        if(emit_from_header) {
          fprintf(stderr, "Statements in %s but not in %s\n",
                  to_file->name, from_file->name);
          emit_from_header = 0;
        }
        
        fprintf(stderr, "<    ");
        raptor_statement_print_as_ntriples(cur->statement, stderr);
        fprintf(stderr, "\n");
      }
      
      to_file->difference_count++;
    }
    cur = cur->next;
  }

  
  /* Reserve the first unused candidate that matches each blank node.
   * The peer links from each trial have already been cleared. */
  b1 = to_file->first_blank;
  while(b1) {

    rdfdiff_blank *b2 = from_file->first_blank;

    while(b2) {

      if(!b2->matched && rdfdiff_blank_equals(b1, b2)) {
        b1->matched = 1;
        b2->matched = 1;
        break;
      }
      
      b2 = b2->next;
      
    }

    if(b2 == 0) {
      if(!brief) {        
#if 0
        fprintf(stderr, "<    ");
        raptor_statement_print_as_ntriples(b1->owner, stderr);
        fprintf(stderr, "\n");
#else
        if(emit_from_header) {
          fprintf(stderr, "Statements in %s but not in %s\n",  to_file->name, from_file->name);
          emit_from_header = 0;
        }

        fprintf(stderr, "<    anonymous node %s\n", b1->blank_id);
#endif        
      }
      
      to_file->difference_count++;
    }
    
    b1 = b1->next;

  }
  
  if(from_file->first) {
    /* The remaining ground triples in from_file had no match in to_file. */
    if(!brief) {

      if(emit_to_header) {
        fprintf(stderr, "Statements in %s but not in %s\n",  from_file->name,
                to_file->name);
        emit_to_header = 0;
      }
      
      cur = from_file->first;
      while(cur) {
        if(!brief) {
          fprintf(stderr, ">    ");
          raptor_statement_print_as_ntriples(cur->statement, stderr);
          fprintf(stderr, "\n");
        }
      
        cur = cur->next;
        from_file->difference_count++;
      }
    }

  }

  if(from_file->first_blank) {
    rdfdiff_blank *blank = from_file->first_blank;
    while(blank) {

      if(!blank->matched) {
        if(!brief) {
#if 0          
          fprintf(stderr, ">    ");
          raptor_statement_print_as_ntriples(blank->owner, stderr);
          fprintf(stderr, "\n");
#else
          if(emit_to_header) {
            fprintf(stderr, "Statements in %s but not in %s\n",  from_file->name, to_file->name);
            emit_to_header = 0;
          }
          fprintf(stderr, ">    anonymous node %s\n", blank->blank_id);
#endif          
        }
        from_file->difference_count++;
      }
    
      blank = blank->next;
      
    }

  }
  
  if(!(from_file->difference_count == 0 &&
        to_file->difference_count == 0)) {

    if(brief)
      fprintf(stderr, "Files differ\n");

    rv = 1;
  }

exit:

  raptor_world_set_log_handler(world, NULL, NULL);

  if(base_uri)
    raptor_free_uri(base_uri);
  
  if(from_file)
    rdfdiff_free_file(from_file);

  if(to_file)
    rdfdiff_free_file(to_file);
  
  if(free_from_string)
    raptor_free_memory(from_string);
    
  if(free_to_string)
    raptor_free_memory(to_string);

  if(from_uri)
    raptor_free_uri(from_uri);

  if(to_uri)
    raptor_free_uri(to_uri);

  raptor_free_world(world);

  return rv;
  
}

