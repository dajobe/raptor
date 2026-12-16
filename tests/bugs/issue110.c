/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue110.c - Generated and explicit blank node IDs must stay distinct.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

typedef struct {
  raptor_term *nodes[2];
  int count;
  int failed;
} path;

/* Each document describes a path of two edges through three distinct
 * blank nodes. Check identity independently of the chosen spelling. */
static void
check_edge(void *data, raptor_statement *s)
{
  path *p = (path*)data;

  if(s->subject->type != RAPTOR_TERM_TYPE_BLANK ||
     s->object->type != RAPTOR_TERM_TYPE_BLANK ||
     raptor_term_equals(s->subject, s->object)) {
    p->failed = 1;
    return;
  }
  if(!p->count) {
    p->nodes[0] = raptor_term_copy(s->subject);
    p->nodes[1] = raptor_term_copy(s->object);
  } else if(!raptor_term_equals(p->nodes[1], s->subject) ||
            raptor_term_equals(p->nodes[0], s->object))
    p->failed = 1;
  p->count++;
}

/* Reset the generator so each case exercises its first allocated ID. */
static int
check_path(raptor_world *world, const char *syntax, char *prefix, int base,
           const char *input)
{
  raptor_parser *parser;
  raptor_uri *uri;
  path p = { { NULL }, 0, 0 };
  int failed;

  if(!raptor_world_is_parser_name(world, syntax))
    return 0;
  raptor_world_set_generate_bnodeid_parameters(world, prefix, base);
  parser = raptor_new_parser(world, syntax);
  if(!parser)
    return 1;
  raptor_parser_set_statement_handler(parser, &p, check_edge);
  uri = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  failed = !uri || raptor_parser_parse_start(parser, uri) ||
           raptor_parser_parse_chunk(parser, (const unsigned char*)input,
                                     strlen(input), 1) ||
           p.failed || p.count != 2;
  if(failed)
    fprintf(stderr, "Expected three distinct blank nodes in %s: %s\n",
            syntax, input);
  raptor_free_term(p.nodes[0]);
  raptor_free_term(p.nodes[1]);
  raptor_free_parser(parser);
  raptor_free_uri(uri);
  return failed;
}

int
main(void)
{
  raptor_world *world = raptor_new_world();
  char prefix[] = "node";
  int failed;

  if(!world || raptor_world_open(world))
    return 1;
  failed = check_path(world, "turtle", NULL, 1,
                      "[] a _:genid1 . _:genid1 a _:genid1_ .");
  failed |= check_path(world, "turtle", NULL, 1,
                       "_:genid1_ a _:genid1 . _:genid1 a [] .");
  failed |= check_path(world, "trig", prefix, 42,
                       "{ [] a _:node42 . _:node42 a _:node42_ . }");
  failed |= check_path(world, "rdfxml", NULL, 1,
      "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
      "<rdf:Description><rdf:type rdf:nodeID='genid1'/></rdf:Description>"
      "<rdf:Description rdf:nodeID='genid1'>"
      "<rdf:type rdf:nodeID='genid1_'/></rdf:Description></rdf:RDF>");
  raptor_free_world(world);
  return failed;
}
