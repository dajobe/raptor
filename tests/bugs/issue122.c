/* TriG graph terms, URI-only graph marks and interrupted graph parsing. */
#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define MAX_STATEMENTS 11

typedef struct {
  raptor_parser *parser;
  raptor_statement *statements[MAX_STATEMENTS];
  int count;
  int marks;
  int failed;
} result;

static void
statement_handler(void *data, raptor_statement *st)
{
  result *r = (result*)data;
  raptor_uri *uri = raptor_parser_get_graph(r->parser);
  if(st->graph && st->graph->type == RAPTOR_TERM_TYPE_URI) {
    if(!uri || !raptor_uri_equals(uri, st->graph->value.uri))
      r->failed = 1;
  } else if(uri)
    r->failed = 1;
  if(uri)
    raptor_free_uri(uri);

  if(r->count >= MAX_STATEMENTS ||
     !(r->statements[r->count] = raptor_statement_copy(st)))
    r->failed = 1;
  else
    r->count++;
}

static void
mark_handler(void *data, raptor_uri *uri, int flags)
{
  result *r = (result*)data;
  int expected = RAPTOR_GRAPH_MARK_DECLARED;
  if(!(r->marks % 2))
    expected |= RAPTOR_GRAPH_MARK_START;
  /* Only the two IRI graphs and explicit default graphs emit marks. */
  if(flags != expected || (r->marks < 4) != (uri != NULL))
    r->failed = 1;
  r->marks++;
}

static int
check_graphs(raptor_world *world, raptor_uri *base, size_t chunk)
{
  static const unsigned char doc[] =
    "PREFIX ex: <http://example.org/> <g> { <> a ex:t }"
    "ex:g = # comment\n { <> a ex:t }";
  result r = { 0 };
  raptor_statement **s = r.statements;
  size_t offset = 0;
  int i;

  r.parser = raptor_new_parser(world, "trig");
  if(!r.parser)
    return 1;
  raptor_parser_set_statement_handler(r.parser, &r, statement_handler);
  raptor_parser_set_graph_mark_handler(r.parser, &r, mark_handler);
  r.failed = raptor_parser_parse_start(r.parser, base);
  while(!r.failed && offset < sizeof(doc) - 1) {
    size_t len = sizeof(doc) - 1 - offset;
    if(len > chunk)
      len = chunk;
    if(raptor_parser_parse_chunk(r.parser, doc + offset, len, 0))
      r.failed = 1;
    offset += len;
  }
  if(!r.failed && raptor_parser_parse_chunk(r.parser, NULL, 0, 1))
    r.failed = 1;
  raptor_free_parser(r.parser);

  /* Copies must still own their graph terms after parser teardown. */
  if(r.count != 2 || r.marks != 4 || !s[0]->graph || !s[1]->graph ||
     !raptor_term_equals(s[0]->graph, s[1]->graph))
    r.failed = 1;
  for(i = 0; i < r.count; i++)
    raptor_free_statement(s[i]);
  if(r.failed)
    fprintf(stderr, "chunk %lu: %d statements, %d marks\n",
            (unsigned long)chunk, r.count, r.marks);
  return r.failed;
}

/* A fatal header error must not restart the push parser on the next chunk.
 * Only the initial, complete default graph triple may be delivered. */
static int
check_rejected_header(raptor_world *world, raptor_uri *base,
                      const char *syntax, const char *doc, int split)
{
  result r = { 0 };
  const unsigned char *input = (const unsigned char*)doc;
  size_t len = strlen(doc);
  size_t first = split ? (size_t)(strstr(doc, "<x>") - doc) : len;
  int i;

  r.parser = raptor_new_parser(world, syntax);
  if(!r.parser)
    return 1;
  raptor_parser_set_statement_handler(r.parser, &r, statement_handler);
  if(raptor_parser_parse_start(r.parser, base) ||
     !raptor_parser_parse_chunk(r.parser, input, first, !split) ||
     (split && !raptor_parser_parse_chunk(r.parser, input + first,
                                          len - first, 1)) ||
     r.count != 1 || r.statements[0]->graph ||
     r.statements[0]->subject->type != RAPTOR_TERM_TYPE_URI ||
     strcmp((const char*)raptor_uri_as_string(r.statements[0]->subject->value.uri),
            "http://example.org/s0")) {
    fprintf(stderr, "%s rejected header (%d chunks): %d statements\n",
            syntax, split + 1, r.count);
    r.failed = 1;
  }
  raptor_free_parser(r.parser);
  for(i = 0; i < r.count; i++)
    raptor_free_statement(r.statements[i]);
  return r.failed;
}

int
main(void)
{
  static const char *invalid[] = {
    "<g> {}", "{ <> a <> }", "<g> = # comment\n {}"
  };
  raptor_world *world = raptor_new_world();
  raptor_uri *base;
  size_t i;
  int failed;

  if(!world || raptor_world_open(world))
    return 1;
  base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  if(!base)
    return 1;
  failed = check_graphs(world, base, 1024) | check_graphs(world, base, 1);
  for(i = 0; i < 2; i++) {
    failed |= check_rejected_header(world, base, "turtle",
        "<s0> <p> <o> . <g> { <a> <b> <c> . } <x> <y> <z> .", (int)i);
    failed |= check_rejected_header(world, base, "trig",
        "<s0> <p> <o> . _:g = { <a> <b> <c> . } <x> <y> <z> .", (int)i);
    failed |= check_rejected_header(world, base, "trig",
        "<s0> <p> <o> . [] = { <a> <b> <c> . } <x> <y> <z> .", (int)i);
    failed |= check_rejected_header(world, base, "trig",
        "<s0> <p> <o> . [ <q> <r> ] = { <a> <b> <c> . } <x> <y> <z> .", (int)i);
    failed |= check_rejected_header(world, base, "trig",
        "<s0> <p> <o> . () = { <a> <b> <c> . } <x> <y> <z> .", (int)i);
    failed |= check_rejected_header(world, base, "trig",
        "<s0> <p> <o> . \"l\" = { <a> <b> <c> . } <x> <y> <z> .", (int)i);
    failed |= check_rejected_header(world, base, "trig",
        "<s0> <p> <o> . <s> <p> _:o = { <a> <b> <c> . } <x> <y> <z> .", (int)i);
    failed |= check_rejected_header(world, base, "trig",
        "<s0> <p> <o> . <g> = . <x> <y> <z> .", (int)i);
  }
  for(i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
    raptor_parser *parser = raptor_new_parser(world, "turtle");
    if(!parser || raptor_parser_parse_start(parser, base) ||
       !raptor_parser_parse_chunk(parser, (const unsigned char*)invalid[i],
                                  strlen(invalid[i]), 1))
      failed = 1;
    raptor_free_parser(parser);
  }
  raptor_free_uri(base);
  raptor_free_world(world);
  return failed;
}
