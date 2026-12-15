/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue121.c - Round-trip blank node cycles through abbreviating serializers.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define CYCLE \
  "_:g1 <http://xmlns.com/foaf/0.1/primaryTopic> _:g2 .\n" \
  "_:g2 <http://xmlns.com/foaf/0.1/isPrimaryTopicOf> _:g1 .\n"
#define RDF "http://www.w3.org/1999/02/22-rdf-syntax-ns#"

static const struct {
  const char *name;
  int count;
  const char *input;
} cases[] = {
  { "cycle", 2, CYCLE },
  { "cycle with branch, self-reference and unrelated triple", 6,
    CYCLE
    "_:self <http://example.org/link> _:self .\n"
    "_:g1 <http://example.org/branch> _:a .\n"
    "_:a <http://example.org/name> \"leaf\" .\n"
    "<http://example.org/s> <http://example.org/label> \"unrelated\" .\n" },
  { "circular list with a shared head", 5,
    "<http://example.org/s> <http://example.org/list> _:head .\n"
    "_:head <" RDF "first> \"a\" .\n"
    "_:head <" RDF "rest> _:tail .\n"
    "_:tail <" RDF "first> \"b\" .\n"
    "_:tail <" RDF "rest> _:head .\n" }
};

#define MAX_TRIPLES 6
typedef struct {
  raptor_statement *triples[MAX_TRIPLES];
  int count;
  int failed;
} graph;

static void
save_statement(void *user_data, raptor_statement *statement)
{
  graph *g = (graph*)user_data;
  if(g->count == MAX_TRIPLES ||
     !(g->triples[g->count] = raptor_statement_copy(statement)))
    g->failed = 1;
  else
    g->count++;
}

static int
parse(raptor_world *world, raptor_uri *base, const char *syntax,
      const unsigned char *data, size_t len, graph *g)
{
  raptor_parser *parser = raptor_new_parser(world, syntax);
  int failed;
  if(!parser)
    return 1;
  raptor_parser_set_statement_handler(parser, g, save_statement);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, data, len, 1) ||
           raptor_parser_get_error_count(parser) || g->failed;
  raptor_free_parser(parser);
  return failed;
}

/* A blank label may change, but distinct blanks must stay distinct. */
typedef struct {
  raptor_term *from[2 * MAX_TRIPLES];
  raptor_term *to[2 * MAX_TRIPLES];
  int count;
} blank_map;

static int
match_term(blank_map *map, raptor_term *from, raptor_term *to)
{
  int i;
  if(from->type != RAPTOR_TERM_TYPE_BLANK || to->type != RAPTOR_TERM_TYPE_BLANK)
    return raptor_term_equals(from, to);
  for(i = 0; i < map->count; i++) {
    if(raptor_term_equals(from, map->from[i]))
      return raptor_term_equals(to, map->to[i]);
    if(raptor_term_equals(to, map->to[i]))
      return 0;
  }
  map->from[map->count] = from;
  map->to[map->count++] = to;
  return 1;
}

/* Try unused triples in any order, undoing bindings on a failed match. */
static int
match_graph(graph *expected, graph *actual, int index, unsigned int used,
            blank_map *map)
{
  raptor_statement *s;
  int i;
  if(index == expected->count)
    return 1;
  s = expected->triples[index];
  for(i = 0; i < actual->count; i++) {
    raptor_statement *t = actual->triples[i];
    int saved = map->count;
    if(used & (1U << i))
      continue;
    if(raptor_term_equals(s->predicate, t->predicate) &&
       match_term(map, s->subject, t->subject) &&
       match_term(map, s->object, t->object) &&
       match_graph(expected, actual, index + 1, used | (1U << i), map))
      return 1;
    map->count = saved;
  }
  return 0;
}

static int
round_trip(raptor_world *world, raptor_uri *base, const char *serializer,
           const char *parser, const char *input, int count)
{
  graph expected = { { NULL }, 0, 0 };
  graph actual = { { NULL }, 0, 0 };
  blank_map map;
  raptor_serializer *writer = NULL;
  void *output = NULL;
  size_t length = 0;
  int i, failed = 1;

  if(parse(world, base, "ntriples", (const unsigned char*)input,
           strlen(input), &expected) || expected.count != count)
    goto cleanup;
  writer = raptor_new_serializer(world, serializer);
  if(!writer || raptor_serializer_start_to_string(writer, base, &output, &length))
    goto cleanup;
  for(i = 0; i < count; i++)
    if(raptor_serializer_serialize_statement(writer, expected.triples[i]))
      break;
  if(raptor_serializer_serialize_end(writer) || i != count || !output ||
     parse(world, base, parser, (const unsigned char*)output, length, &actual) ||
     actual.count != count)
    goto cleanup;
  map.count = 0;
  failed = !match_graph(&expected, &actual, 0, 0, &map);

 cleanup:
  if(writer)
    raptor_free_serializer(writer);
  if(output)
    raptor_free_memory(output);
  for(i = 0; i < expected.count; i++)
    raptor_free_statement(expected.triples[i]);
  for(i = 0; i < actual.count; i++)
    raptor_free_statement(actual.triples[i]);
  return failed;
}

int
main(void)
{
  static const char * const formats[][2] = {
    { "turtle", "turtle" }, { "rdfxml-abbrev", "rdfxml" }
  };
  raptor_world *world = raptor_new_world();
  raptor_uri *base;
  size_t i, j;
  int failures = 0;

  if(!world || raptor_world_open(world))
    return 1;
  base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  if(!base) {
    raptor_free_world(world);
    return 1;
  }
  for(i = 0; i < sizeof(formats) / sizeof(formats[0]); i++) {
    const char *serializer = formats[i][0];
    const char *parser = formats[i][1];
    if(!raptor_world_is_parser_name(world, "ntriples") ||
       !raptor_world_is_parser_name(world, parser) ||
       !raptor_world_is_serializer_name(world, serializer))
      continue;
    for(j = 0; j < sizeof(cases) / sizeof(cases[0]); j++) {
      if(round_trip(world, base, serializer, parser, cases[j].input,
                    cases[j].count)) {
        fprintf(stderr, "%s failed to round-trip %s\n", serializer, cases[j].name);
        failures++;
      }
    }
  }
  raptor_free_uri(base);
  raptor_free_world(world);
  return failures;
}
