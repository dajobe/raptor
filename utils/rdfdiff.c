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
 * Two graphs are equal if they are isomorphic: the blank nodes of one can
 * be renamed, one to one, so that both have exactly the same triples. The
 * test is exact. Graph names are ignored, and duplicate triples count once.
 *
 * Triples with no blank nodes (ground triples) are compared directly. For
 * each distinct one in "to", remove its match, if any, from "from". What is
 * left on either side is a difference.
 *
 * A triple with a blank node is an arc of its blank subject, its blank
 * object or both. Every arc gets an integer label that stands for all of it
 * except the blank node at the other end. The blank nodes of both graphs
 * are then divided into cells, such that nodes in different cells cannot
 * correspond:
 *
 * 1. Start with a cell for each distinct list of arc labels.
 *
 * 2. Refine. For a cell W, count the arcs with each label from each node to
 *    nodes in W. Nodes of one cell with different counts cannot correspond,
 *    so split them up. Repeat with the new cells until nothing changes. If
 *    a cell has more nodes from one graph than from the other, the graphs
 *    differ.
 *
 * 3. Search. When a cell holds just one node from each graph, the two are
 *    paired. If larger cells remain, take a "to" node from one and suppose
 *    that it is paired with a "from" node of the same cell. Put the two in
 *    a cell of their own, refine, and carry on until every cell is a pair.
 *    If some cell becomes unbalanced, undo the splits and try the next
 *    "from" node.
 *
 * When every cell is a pair and refining changes nothing, both nodes of
 * each pair have the same arcs to both nodes of every other pair. The pairs
 * are then the renaming required. Every "from" node that could be right is
 * tried, so if there is a renaming, one is found.
 *
 * For example, a ring of six nodes and two rings of three, with the same
 * arcs both ways round, each have one cell of six nodes that all look
 * alike. Pairing any two nodes splits their neighbors from the rest. The
 * neighbors are joined to each other in a ring of three but not in a ring
 * of six, so every attempt fails and the graphs differ.
 *
 * Regions keep the search from repeating work. Once nodes are paired, all
 * nodes of a cell have the same arcs to them, so paired nodes no longer
 * matter. The unpaired "to" nodes fall into regions not joined to each
 * other, such as separate parts of the graph or the spokes of a hub. When a
 * whole region has been paired, the choices made in it are final: another
 * choice would only swap it for an identical region. Failing to pair one
 * region never means retrying another that was already finished.
 *
 * Differences in blank nodes
 *
 * Any set of nodes to report is a choice, since one changed triple can
 * affect how every node looks. If cells become unbalanced in steps 1 or 2,
 * stop and report the surplus nodes. These are the nodes where the first
 * difference shows, and fixing it may reveal others. If a region cannot be
 * paired in step 3, report all its nodes and the "from" nodes left over.
 *
 * Limitations
 *
 * No method is known that is fast for every graph. The search can take time
 * exponential in the size of a region, but only for highly symmetric graphs
 * built so that refining cannot tell nodes apart. Most graphs need little
 * or no search. With A arcs, sorting takes O(A log A) term comparisons and
 * refining without search is close to that. Stack use does not depend on
 * the graphs. Memory for a search is at worst quadratic in the number of
 * blank nodes.
 *
 * Ground triple deduplication and matching take quadratic time in the
 * number of ground triples. Blank node lookup during parsing is linear in
 * the number of blank nodes for each triple.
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
#define RAPTOR_REALLOC(type, ptr, size)	(type)realloc(ptr, size)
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

typedef struct rdfdiff_blank_s rdfdiff_blank;

/* One ground triple in a file's list. Each link owns its statement. */
typedef struct rdfdiff_link_s {
  struct rdfdiff_link_s *next;
  raptor_statement *statement;
} rdfdiff_link;

/* One triple as seen from a blank node. The triple _:a p _:b is stored
 * twice: as an outgoing arc of a with blank=b, and as an incoming arc of b
 * with blank=a. The self-loop _:a p _:a gives a both arcs. Each arc owns
 * its statement and borrows blank. */
typedef struct {
  raptor_statement *statement;
  rdfdiff_blank *blank;         /* blank node at the other end, or NULL */
  int outgoing;                 /* non-zero if this node is the subject */
  int label;                    /* same for arcs that are equal apart from
                                 * blank; set by rdfdiff_label_arcs() */
} rdfdiff_arc;

/* One entry per blank label in a file. Each file owns its blank nodes and
 * they own their labels and arcs. Fields from index onwards are used only
 * when matching. */
struct rdfdiff_blank_s {
  struct rdfdiff_blank_s *next;
  char *blank_id;
  rdfdiff_arc *arcs;            /* array */
  int arc_count;                /* arcs in use */
  int arc_size;                 /* arcs allocated */
  int index;                    /* unique number across both files */
  int is_to;                    /* non-zero if from the "to" file */
  int position;                 /* where this is in rdfdiff_matcher nodes */
  int cell;                     /* index of the cell holding this node */
  int visit;                    /* temporary mark during region discovery */
  int failed;                   /* "to" node in a region with no match */
  int matched;                  /* result: not part of a difference */
};

/* A set of nodes from both files that may correspond. Its nodes are next to
 * each other in rdfdiff_matcher nodes, in no particular order. A cell is
 * split by moving nodes from its end to a new cell. Undoing the splits
 * newest first therefore only has to move the boundaries back. */
typedef struct {
  int start;                    /* position of the first node */
  int size;                     /* number of nodes */
  int to_count;                 /* number of these from the "to" file */
  int parent;                   /* cell that this was split from */
  int queued;                   /* non-zero if waiting to be refined with */
} rdfdiff_cell;

/* The arcs with one label from a node to the cell being refined with. */
typedef struct {
  int label;
  rdfdiff_blank *blank;
  int count;
} rdfdiff_touch;

/* One choice in the search: the "to" node being paired, its region and the
 * "from" nodes to try. Both lists are kept in rdfdiff_matcher stack. */
typedef struct {
  rdfdiff_blank *blank;         /* "to" node to pair */
  int cell_count;               /* number of cells before the choice */
  int region;                   /* stack index of the region, up to... */
  int candidates;               /* ...the "from" nodes to try, up to... */
  int end;                      /* ...here */
  int next_candidate;           /* stack index of the next one to try */
  int next_region;              /* stack index of region nodes to check */
} rdfdiff_frame;

/* Working state for matching the blank nodes of two files. It owns the
 * arrays and borrows the nodes. */
typedef struct {
  rdfdiff_blank **nodes;        /* all nodes of both files, grouped by cell */
  int node_count;
  rdfdiff_cell *cells;          /* room for one per node */
  int cell_count;
  int unbalanced;               /* non-zero if a cell has unequal sides */
  int *queue;                   /* circular; cells to refine with */
  int queue_first;
  int queue_count;
  rdfdiff_touch *touches;       /* room for every arc between blanks */
  rdfdiff_frame *frames;        /* choices made; room for one per node */
  int frame_count;
  rdfdiff_blank **stack;        /* lists for the frames */
  int stack_count;
  int stack_size;
} rdfdiff_matcher;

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
  int blank_count;              /* number of blank nodes */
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
static rdfdiff_blank *rdfdiff_new_blank(char *blank_id);
static void rdfdiff_free_blank(rdfdiff_blank *blank);

static void rdfdiff_log_handler(void *data, raptor_log_message *message);

static void rdfdiff_collect_statements(void *user_data, raptor_statement *statement);

int main(int argc, char *argv[]);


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
rdfdiff_new_blank(char *blank_id)
{
  rdfdiff_blank *blank = RAPTOR_CALLOC(rdfdiff_blank*, 1, sizeof(*blank));

  if(blank) {
    size_t blank_id_len = strlen(blank_id);
    blank->blank_id = RAPTOR_MALLOC(char*, blank_id_len + 1);
    if(!blank->blank_id) {
      rdfdiff_free_blank(blank);
      return NULL;
    }

    memcpy(blank->blank_id, blank_id, blank_id_len + 1);
  }
  
  return blank;
}


/* Release the label and arcs but not the nodes at their other ends. */
static void
rdfdiff_free_blank(rdfdiff_blank *blank)
{
  int i;

  if(blank->blank_id)
    RAPTOR_FREE(char*, blank->blank_id);

  for(i = 0; i < blank->arc_count; i++)
    raptor_free_statement(blank->arcs[i].statement);

  if(blank->arcs)
    RAPTOR_FREE(rdfdiff_arc*, blank->arcs);

  RAPTOR_FREE(rdfdiff_blank, blank);

}


/* qsort() callback for an array of arc pointers. Order arcs by everything
 * except any blank node at the other end. */
static int
rdfdiff_arc_compare(const void *p1, const void *p2)
{
  const rdfdiff_arc *a1 = *(rdfdiff_arc* const*)p1;
  const rdfdiff_arc *a2 = *(rdfdiff_arc* const*)p2;
  int d;

  if(a1->outgoing != a2->outgoing)
    return a1->outgoing - a2->outgoing;

  if(!a1->blank != !a2->blank)
    return a1->blank ? -1 : 1;

  d = raptor_term_compare(a1->statement->predicate, a2->statement->predicate);
  if(d || a1->blank)
    return d;

  if(a1->outgoing)
    return raptor_term_compare(a1->statement->object, a2->statement->object);
  return raptor_term_compare(a1->statement->subject, a2->statement->subject);
}


/* qsort() callback for the labelled arcs of one node. Return 0 only for
 * duplicate triples. */
static int
rdfdiff_arc_label_compare(const void *p1, const void *p2)
{
  const rdfdiff_arc *a1 = (const rdfdiff_arc*)p1;
  const rdfdiff_arc *a2 = (const rdfdiff_arc*)p2;

  if(a1->label != a2->label)
    return a1->label - a2->label;

  return a1->blank ? a1->blank->index - a2->blank->index : 0;
}


/* qsort() callback for an array of node pointers. Return 0 if the nodes
 * have the same list of arc labels. */
static int
rdfdiff_blank_compare(const void *p1, const void *p2)
{
  const rdfdiff_blank *b1 = *(rdfdiff_blank* const*)p1;
  const rdfdiff_blank *b2 = *(rdfdiff_blank* const*)p2;
  int i;

  if(b1->arc_count != b2->arc_count)
    return b1->arc_count - b2->arc_count;

  for(i = 0; i < b1->arc_count; i++)
    if(b1->arcs[i].label != b2->arcs[i].label)
      return b1->arcs[i].label - b2->arcs[i].label;

  return 0;
}


/* qsort() callback to bring together touches for the same label and node. */
static int
rdfdiff_touch_label_compare(const void *p1, const void *p2)
{
  const rdfdiff_touch *t1 = (const rdfdiff_touch*)p1;
  const rdfdiff_touch *t2 = (const rdfdiff_touch*)p2;

  if(t1->label != t2->label)
    return t1->label - t2->label;

  return t1->blank->index - t2->blank->index;
}


/* qsort() callback to order touches by cell and then by count. */
static int
rdfdiff_touch_count_compare(const void *p1, const void *p2)
{
  const rdfdiff_touch *t1 = (const rdfdiff_touch*)p1;
  const rdfdiff_touch *t2 = (const rdfdiff_touch*)p2;

  if(t1->blank->cell != t2->blank->cell)
    return t1->blank->cell - t2->blank->cell;

  return t1->count - t2->count;
}


/* Label the arcs of all nodes, then sort the arcs of each node and remove
 * duplicate triples. Return 0 on success. */
static int
rdfdiff_label_arcs(rdfdiff_matcher *m)
{
  rdfdiff_arc **arcs;
  size_t count = 0;
  size_t n = 0;
  int label = 0;
  int i, j;

  for(i = 0; i < m->node_count; i++)
    count += m->nodes[i]->arc_count;

  arcs = RAPTOR_CALLOC(rdfdiff_arc**, count, sizeof(*arcs));
  if(!arcs)
    return 1;

  for(i = 0; i < m->node_count; i++)
    for(j = 0; j < m->nodes[i]->arc_count; j++)
      arcs[n++] = &m->nodes[i]->arcs[j];

  qsort(arcs, count, sizeof(*arcs), rdfdiff_arc_compare);
  for(n = 0; n < count; n++) {
    if(n && rdfdiff_arc_compare(&arcs[n - 1], &arcs[n]))
      label++;
    arcs[n]->label = label;
  }
  RAPTOR_FREE(rdfdiff_arc**, arcs);

  for(i = 0; i < m->node_count; i++) {
    rdfdiff_blank *blank = m->nodes[i];
    int kept = 0;

    qsort(blank->arcs, blank->arc_count, sizeof(*blank->arcs),
          rdfdiff_arc_label_compare);
    for(j = 0; j < blank->arc_count; j++) {
      if(kept &&
         !rdfdiff_arc_label_compare(&blank->arcs[kept - 1], &blank->arcs[j]))
        raptor_free_statement(blank->arcs[j].statement);
      else
        blank->arcs[kept++] = blank->arcs[j];
    }
    blank->arc_count = kept;
  }

  return 0;
}


/* Add a cell to the queue of cells to refine with, if not already there. */
static void
rdfdiff_queue_cell(rdfdiff_matcher *m, int cell)
{
  if(m->cells[cell].queued)
    return;

  m->cells[cell].queued = 1;
  m->queue[(m->queue_first + m->queue_count++) % m->node_count] = cell;
}


/* Remove and return the oldest cell in the queue, which must not be empty. */
static int
rdfdiff_unqueue_cell(rdfdiff_matcher *m)
{
  int cell = m->queue[m->queue_first];

  m->queue_first = (m->queue_first + 1) % m->node_count;
  m->queue_count--;
  m->cells[cell].queued = 0;
  return cell;
}


/* Make a new cell from a range of the node array. Return its index. */
static int
rdfdiff_new_cell(rdfdiff_matcher *m, int start, int size, int parent)
{
  int index = m->cell_count++;
  rdfdiff_cell *cell = &m->cells[index];
  int i;

  cell->start = start;
  cell->size = size;
  cell->to_count = 0;
  cell->parent = parent;
  cell->queued = 0;

  for(i = start; i < start + size; i++) {
    m->nodes[i]->position = i;
    m->nodes[i]->cell = index;
    cell->to_count += m->nodes[i]->is_to;
  }

  if(cell->to_count * 2 != size)
    m->unbalanced = 1;

  return index;
}


/* Split the last nodes of a cell into a new cell. Return its index. */
static int
rdfdiff_split_cell(rdfdiff_matcher *m, int parent, int size)
{
  rdfdiff_cell *cell = &m->cells[parent];
  int index;

  cell->size -= size;
  index = rdfdiff_new_cell(m, cell->start + cell->size, size, parent);
  cell->to_count -= m->cells[index].to_count;
  return index;
}


/* Undo the newest splits until cell_count cells are left. Those cells must
 * have been balanced and fully refined, so the queue can be dropped. */
static void
rdfdiff_undo_splits(rdfdiff_matcher *m, int cell_count)
{
  while(m->queue_count)
    rdfdiff_unqueue_cell(m);

  while(m->cell_count > cell_count) {
    rdfdiff_cell *cell = &m->cells[--m->cell_count];
    int i;

    for(i = cell->start; i < cell->start + cell->size; i++)
      m->nodes[i]->cell = cell->parent;
    m->cells[cell->parent].size += cell->size;
    m->cells[cell->parent].to_count += cell->to_count;
  }

  m->unbalanced = 0;
}


/* Move a node to another position in its cell. */
static void
rdfdiff_move_node(rdfdiff_matcher *m, rdfdiff_blank *blank, int position)
{
  rdfdiff_blank *other = m->nodes[position];

  m->nodes[blank->position] = other;
  other->position = blank->position;
  m->nodes[position] = blank;
  blank->position = position;
}


/* Split one cell by the counts in touches, which are for different nodes of
 * that cell in increasing order of count. Other nodes have a count of 0.
 * Queue the new cells. If the cell was not already queued, the largest part
 * can be left out: counts for the whole cell are known to agree, so the
 * other parts determine it. This is what keeps refining fast. */
static void
rdfdiff_split_by_count(rdfdiff_matcher *m, const rdfdiff_touch *touches,
                       int count)
{
  int parent = touches[0].blank->cell;
  int end = m->cells[parent].start + m->cells[parent].size;
  int first_new = m->cell_count;
  int largest = parent;
  int i;

  for(i = count - 1; i >= 0; i--)
    rdfdiff_move_node(m, touches[i].blank, --end);

  /* Split from the end, leaving the nodes with the lowest count. */
  while(count) {
    int size = 1;

    while(size < count &&
          touches[count - 1 - size].count == touches[count - 1].count)
      size++;
    if(size == m->cells[parent].size)
      break;
    rdfdiff_split_cell(m, parent, size);
    count -= size;
  }

  if(m->cells[parent].queued)
    largest = -1;
  else {
    for(i = first_new; i < m->cell_count; i++)
      if(m->cells[i].size > m->cells[largest].size)
        largest = i;
    if(largest != parent)
      rdfdiff_queue_cell(m, parent);
  }
  for(i = first_new; i < m->cell_count; i++)
    if(i != largest)
      rdfdiff_queue_cell(m, i);
}


/* Split cells until all nodes in each cell have the same number of arcs
 * with each label to every cell. Stop early, leaving m->unbalanced set, if
 * some cell gets more nodes from one file than from the other. */
static void
rdfdiff_refine(rdfdiff_matcher *m)
{
  while(m->queue_count && !m->unbalanced) {
    const rdfdiff_cell *cell = &m->cells[rdfdiff_unqueue_cell(m)];
    rdfdiff_touch *touches = m->touches;
    int touch_count = 0;
    int count = 0;
    int i, j;

    /* Collect the nodes at the other ends of the arcs of this cell. */
    for(i = cell->start; i < cell->start + cell->size; i++) {
      const rdfdiff_blank *blank = m->nodes[i];

      for(j = 0; j < blank->arc_count; j++) {
        if(!blank->arcs[j].blank)
          continue;
        touches[touch_count].label = blank->arcs[j].label;
        touches[touch_count].blank = blank->arcs[j].blank;
        touches[touch_count].count = 1;
        touch_count++;
      }
    }

    /* Merge those for the same label and node by adding the counts. */
    qsort(touches, touch_count, sizeof(*touches), rdfdiff_touch_label_compare);
    for(i = 0; i < touch_count; i++) {
      if(count &&
         !rdfdiff_touch_label_compare(&touches[count - 1], &touches[i]))
        touches[count - 1].count++;
      else
        touches[count++] = touches[i];
    }

    /* For each label, split each cell that was reached. */
    for(i = 0; i < count && !m->unbalanced; i = j) {
      int first, last;

      for(j = i + 1; j < count && touches[j].label == touches[i].label; j++)
        ;
      qsort(&touches[i], j - i, sizeof(*touches), rdfdiff_touch_count_compare);

      for(first = i; first < j; first = last) {
        int reached = touches[first].blank->cell;

        for(last = first + 1;
            last < j && touches[last].blank->cell == reached;
            last++)
          ;
        rdfdiff_split_by_count(m, &touches[first], last - first);
      }
    }
  }
}


/* Return 1 if a node is in a cell with one node from each file. */
static int
rdfdiff_is_paired(const rdfdiff_matcher *m, const rdfdiff_blank *blank)
{
  return m->cells[blank->cell].size == 2;
}


/* Add a node to the lists for the newest frame. Return 0 on success. */
static int
rdfdiff_push_node(rdfdiff_matcher *m, rdfdiff_blank *blank)
{
  if(m->stack_count == m->stack_size) {
    int size = m->stack_size * 2;
    rdfdiff_blank **stack = RAPTOR_REALLOC(rdfdiff_blank**, m->stack,
                                           size * sizeof(*stack));
    if(!stack)
      return 1;

    m->stack = stack;
    m->stack_size = size;
  }

  m->stack[m->stack_count++] = blank;
  return 0;
}


/* Start a choice for an unpaired "to" node. Its region is every "to" node
 * that can be reached from it through unpaired nodes. Choose a node in the
 * region from the smallest cell to minimize branching; the candidates are
 * the "from" nodes in that cell. Return 0 on success. */
static int
rdfdiff_push_frame(rdfdiff_matcher *m, rdfdiff_blank *blank)
{
  rdfdiff_frame *frame = &m->frames[m->frame_count++];
  const rdfdiff_cell *cell;
  rdfdiff_blank *best = blank;
  int i, j;

  frame->cell_count = m->cell_count;
  frame->region = m->stack_count;

  if(rdfdiff_push_node(m, blank))
    return 1;
  blank->visit = 1;
  for(i = frame->region; i < m->stack_count; i++) {
    const rdfdiff_blank *reached = m->stack[i];

    for(j = 0; j < reached->arc_count; j++) {
      rdfdiff_blank *other = reached->arcs[j].blank;

      if(!other || other->visit || rdfdiff_is_paired(m, other))
        continue;
      if(rdfdiff_push_node(m, other)) {
        for(i = frame->region; i < m->stack_count; i++)
          m->stack[i]->visit = 0;
        return 1;
      }
      other->visit = 1;
    }
  }

  for(i = frame->region; i < m->stack_count; i++) {
    rdfdiff_blank *node = m->stack[i];

    node->visit = 0;
    if(m->cells[node->cell].size < m->cells[best->cell].size)
      best = node;
  }

  frame->blank = best;
  cell = &m->cells[best->cell];
  frame->candidates = m->stack_count;
  for(i = cell->start; i < cell->start + cell->size; i++)
    if(!m->nodes[i]->is_to && rdfdiff_push_node(m, m->nodes[i]))
      return 1;

  frame->end = m->stack_count;
  frame->next_candidate = frame->candidates;
  frame->next_region = frame->region;
  return 0;
}


/* Put two nodes of the same larger cell in a cell of their own and refine. */
static void
rdfdiff_pair_nodes(rdfdiff_matcher *m, rdfdiff_blank *b1, rdfdiff_blank *b2)
{
  int parent = b1->cell;
  int end = m->cells[parent].start + m->cells[parent].size;

  rdfdiff_move_node(m, b1, end - 1);
  rdfdiff_move_node(m, b2, end - 2);
  rdfdiff_queue_cell(m, rdfdiff_split_cell(m, parent, 2));
  rdfdiff_refine(m);
}


/* Search for a way to pair all the nodes in the region of an unpaired "to"
 * node. On success the region is left paired. If there is no way, undo
 * everything and mark the nodes of the region as failed. Frames stand in
 * for recursion. Return 0 unless out of memory. */
static int
rdfdiff_match_region(rdfdiff_matcher *m, rdfdiff_blank *blank)
{
  int try_next = 1;             /* newest frame needs another candidate */
  int i;

  if(rdfdiff_push_frame(m, blank))
    return 1;

  while(m->frame_count) {
    rdfdiff_frame *frame = &m->frames[m->frame_count - 1];

    if(try_next) {
      rdfdiff_undo_splits(m, frame->cell_count);

      if(frame->next_candidate < frame->end) {
        rdfdiff_pair_nodes(m, frame->blank, m->stack[frame->next_candidate++]);
        frame->next_region = frame->region;
        try_next = m->unbalanced;
        continue;
      }

      /* No candidate works, so the choice before this one was wrong. */
      if(m->frame_count == 1)
        for(i = frame->region; i < frame->candidates; i++)
          m->stack[i]->failed = 1;
    } else {
      /* Pair what is left of this region, one smaller region at a time. */
      while(frame->next_region < frame->candidates &&
            rdfdiff_is_paired(m, m->stack[frame->next_region]))
        frame->next_region++;

      if(frame->next_region < frame->candidates) {
        if(rdfdiff_push_frame(m, m->stack[frame->next_region]))
          return 1;
        try_next = 1;
        continue;
      }
    }

    /* This region is finished, with or without success. */
    m->stack_count = frame->region;
    m->frame_count--;
  }

  return 0;
}


/* Mark as many nodes in each cell as matched as there are on both sides,
 * leaving out "to" nodes in failed regions. The rest are differences. */
static void
rdfdiff_mark_matched(rdfdiff_matcher *m)
{
  int i, j;

  for(i = 0; i < m->cell_count; i++) {
    const rdfdiff_cell *cell = &m->cells[i];
    int to_left = 0;
    int from_left = 0;

    for(j = cell->start; j < cell->start + cell->size; j++) {
      if(!m->nodes[j]->is_to)
        from_left++;
      else if(!m->nodes[j]->failed)
        to_left++;
    }
    if(to_left > from_left)
      to_left = from_left;
    else
      from_left = to_left;

    for(j = cell->start; j < cell->start + cell->size; j++) {
      rdfdiff_blank *blank = m->nodes[j];

      if(!blank->is_to)
        blank->matched = (from_left-- > 0);
      else if(!blank->failed)
        blank->matched = (to_left-- > 0);
    }
  }
}


/* Allocate the arrays and make the first cells from the nodes of two files.
 * There must be at least one node. Return 0 on success. On failure, the
 * caller still has to call rdfdiff_free_matcher(). */
static int
rdfdiff_init_matcher(rdfdiff_matcher *m, rdfdiff_file *from, rdfdiff_file *to)
{
  size_t arc_count = 0;
  rdfdiff_blank *blank;
  int start = 0;
  int i;

  memset(m, 0, sizeof(*m));
  m->node_count = from->blank_count + to->blank_count;
  m->stack_size = m->node_count;
  m->nodes = RAPTOR_CALLOC(rdfdiff_blank**, m->node_count, sizeof(*m->nodes));
  m->cells = RAPTOR_CALLOC(rdfdiff_cell*, m->node_count, sizeof(*m->cells));
  m->queue = RAPTOR_CALLOC(int*, m->node_count, sizeof(*m->queue));
  m->frames = RAPTOR_CALLOC(rdfdiff_frame*, m->node_count, sizeof(*m->frames));
  m->stack = RAPTOR_CALLOC(rdfdiff_blank**, m->stack_size, sizeof(*m->stack));
  if(!m->nodes || !m->cells || !m->queue || !m->frames || !m->stack)
    return 1;

  i = 0;
  for(blank = from->first_blank; blank; blank = blank->next)
    m->nodes[i++] = blank;
  for(blank = to->first_blank; blank; blank = blank->next) {
    blank->is_to = 1;
    m->nodes[i++] = blank;
  }
  for(i = 0; i < m->node_count; i++)
    m->nodes[i]->index = i;

  if(rdfdiff_label_arcs(m))
    return 1;

  for(i = 0; i < m->node_count; i++)
    arc_count += m->nodes[i]->arc_count;
  m->touches = RAPTOR_CALLOC(rdfdiff_touch*, arc_count, sizeof(*m->touches));
  if(!m->touches)
    return 1;

  qsort(m->nodes, m->node_count, sizeof(*m->nodes), rdfdiff_blank_compare);
  for(i = 1; i <= m->node_count; i++) {
    if(i == m->node_count ||
       rdfdiff_blank_compare(&m->nodes[i - 1], &m->nodes[i])) {
      rdfdiff_queue_cell(m, rdfdiff_new_cell(m, start, i - start, -1));
      start = i;
    }
  }

  return 0;
}


/* Free the arrays of a matcher but not the nodes. */
static void
rdfdiff_free_matcher(rdfdiff_matcher *m)
{
  if(m->nodes)
    RAPTOR_FREE(rdfdiff_blank**, m->nodes);
  if(m->cells)
    RAPTOR_FREE(rdfdiff_cell*, m->cells);
  if(m->queue)
    RAPTOR_FREE(int*, m->queue);
  if(m->touches)
    RAPTOR_FREE(rdfdiff_touch*, m->touches);
  if(m->frames)
    RAPTOR_FREE(rdfdiff_frame*, m->frames);
  if(m->stack)
    RAPTOR_FREE(rdfdiff_blank**, m->stack);
}


/* Match the blank nodes of two files and set matched on each node. All of
 * them are matched if and only if the triples with blank nodes are
 * isomorphic. In brief mode, stop at the first region that has no match.
 * Return 0 on success or 1 if out of memory. */
static int
rdfdiff_match_blanks(rdfdiff_file *from, rdfdiff_file *to)
{
  rdfdiff_matcher matcher;
  rdfdiff_blank *blank;
  int rv;

  if(!from->blank_count && !to->blank_count)
    return 0;

  rv = rdfdiff_init_matcher(&matcher, from, to);
  if(!rv) {
    rdfdiff_refine(&matcher);

    if(!matcher.unbalanced) {
      for(blank = to->first_blank; blank && !rv; blank = blank->next) {
        if(blank->failed || rdfdiff_is_paired(&matcher, blank))
          continue;
        rv = rdfdiff_match_region(&matcher, blank);
        if(brief && blank->failed)
          break;
      }
    }

    rdfdiff_mark_matched(&matcher);
  }
  rdfdiff_free_matcher(&matcher);

  if(rv)
    fprintf(stderr, "%s: Internal Error\n", program);

  return rv;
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
    rv_blank = rdfdiff_new_blank(blank_id);
    if(rv_blank) {
      file->blank_count++;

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


/* Append a copy of a triple to the arcs of a blank node. other is the
 * blank node at the other end, or NULL. Duplicates are removed later by
 * rdfdiff_label_arcs(). Return 0 on success. */
static int
rdfdiff_add_arc(rdfdiff_blank *blank, raptor_statement *statement,
                rdfdiff_blank *other, int outgoing)
{
  rdfdiff_arc *arc;

  if(blank->arc_count == blank->arc_size) {
    int size = blank->arc_size ? blank->arc_size * 2 : 4;
    rdfdiff_arc *arcs = RAPTOR_REALLOC(rdfdiff_arc*, blank->arcs,
                                       size * sizeof(*arcs));
    if(!arcs)
      goto failed;

    blank->arcs = arcs;
    blank->arc_size = size;
  }

  arc = &blank->arcs[blank->arc_count];
  arc->statement = raptor_statement_copy(statement);
  if(!arc->statement)
    goto failed;

  arc->blank = other;
  arc->outgoing = outgoing;
  arc->label = 0;
  blank->arc_count++;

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


/* Find a ground triple, ignoring graph names, or return NULL. Literal
 * language tags match regardless of case. On a match, optionally supply
 * its predecessor so the caller can unlink it without a second search. */
static rdfdiff_link*
rdfdiff_statement_find(rdfdiff_file* file, const raptor_statement *statement,
                       rdfdiff_link** prev_p)
{
  rdfdiff_link* prev = NULL;
  rdfdiff_link* cur = file->first;
  
  while(cur) {
    if(raptor_statement_equals(cur->statement, statement)) {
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


/* Parser callback for both inputs. Store a ground triple in the file's
 * list unless it is a duplicate. Otherwise add the triple to the arcs of
 * its blank subject, its blank object or both. On failure, count an error
 * so that main() rejects the incomplete input, and abort the parser. */
static void
rdfdiff_collect_statements(void *user_data, raptor_statement *statement)
{
  int rv = 0;
  rdfdiff_file* file = (rdfdiff_file*)user_data;

  if(statement->subject->type == RAPTOR_TERM_TYPE_BLANK ||
     statement->object->type  == RAPTOR_TERM_TYPE_BLANK) {
    rdfdiff_blank *subject_blank = NULL;
    rdfdiff_blank *object_blank = NULL;

    file->statement_count++;

    if(statement->subject->type == RAPTOR_TERM_TYPE_BLANK) {
      subject_blank = rdfdiff_lookup_blank(file,
                        (char *)statement->subject->value.blank.string);
      if(!subject_blank) {
        fprintf(stderr, "%s: Internal Error\n", program);
        rv = 1;
      }
    }

    if(rv == 0 && statement->object->type == RAPTOR_TERM_TYPE_BLANK) {
      object_blank = rdfdiff_lookup_blank(file,
                       (char *)statement->object->value.blank.string);
      if(!object_blank) {
        fprintf(stderr, "%s: Internal Error\n", program);
        rv = 1;
      }
    }

    if(rv == 0 && subject_blank)
      rv = rdfdiff_add_arc(subject_blank, statement, object_blank, 1);

    if(rv == 0 && object_blank)
      rv = rdfdiff_add_arc(object_blank, statement, subject_blank, 0);

  } else {
    if(rdfdiff_statement_exists(file, statement))
      return;

    file->statement_count++;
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
 * world initialization failure, parse failure or lack of memory. */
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

  if(rdfdiff_match_blanks(from_file, to_file)) {
    rv = 1;
    goto exit;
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

  
  /* Report the "to" blank nodes that had no match. */
  b1 = to_file->first_blank;
  while(b1) {

    if(!b1->matched) {
      if(!brief) {        
        if(emit_from_header) {
          fprintf(stderr, "Statements in %s but not in %s\n",  to_file->name, from_file->name);
          emit_from_header = 0;
        }

        fprintf(stderr, "<    anonymous node %s\n", b1->blank_id);
      }
      
      to_file->difference_count++;
    }
    
    b1 = b1->next;

  }
  
  if(from_file->first) {
    /* The remaining ground triples in from_file had no match in to_file. */
    if(!brief && emit_to_header) {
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

  if(from_file->first_blank) {
    rdfdiff_blank *blank = from_file->first_blank;
    while(blank) {

      if(!blank->matched) {
        if(!brief) {
          if(emit_to_header) {
            fprintf(stderr, "Statements in %s but not in %s\n",  from_file->name, to_file->name);
            emit_to_header = 0;
          }
          fprintf(stderr, ">    anonymous node %s\n", blank->blank_id);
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

