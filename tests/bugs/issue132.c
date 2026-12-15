/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue132.c - Raptor test for GitHub issue 132
 * N-Triples parser keeps a triple after an invalid string escape
 *
 * Each bad line must log exactly one error and produce no triple, and
 * the good lines around it must still be parsed.  The same terms must
 * also fail when parsed with raptor_new_term_from_counted_string().
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

typedef struct {
  int errors;
  int statements;
  int logged_trailing_input;
} parse_result;

static void
issue132_log_handler(void *user_data, raptor_log_message *message)
{
  parse_result *result = (parse_result*)user_data;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR)
    result->errors++;
  if(strstr(message->text, "trailing input"))
    result->logged_trailing_input = 1;
}

static void
issue132_statement_handler(void *user_data, raptor_statement *statement)
{
  parse_result *result = (parse_result*)user_data;
  (void)statement;
  result->statements++;
}

/* Object terms that must be rejected, and what follows them on the line */
typedef struct {
  const char *object;
  const char *line_end;
} bad_object;

static const bad_object bad_objects[] = {
  /* illegal string escape */
  { "\"a\\q\"", " . # trailing input" },
  /* illegal hex digit in \u escape */
  { "\"a\\uZZZZ\"", " . # trailing input" },
  /* code point above U+10FFFF */
  { "\"a\\U00110000\"", " ." },
  /* \u escape runs over the end of the input */
  { "\"a\\u12", "" },
  /* \ at the end of the input */
  { "\"a\\", "" },
  /* escaped space in a URI */
  { "<http://example.org/\\u0020>", " ." },
  /* datatype URI is not absolute */
  { "\"z\"^^<relative>", " ." },
  /* A literal cannot have both a language tag and a datatype (issue 136). */
  { "\"x\"@en^^<http://example.org/dt>", " ." }
};

#define GOOD_LINE "<http://example.org/s> <http://example.org/p> \"ok\" .\n"
#define BAD_PREFIX "<http://example.org/s> <http://example.org/p> "

static int
issue132_parse(raptor_world *world, raptor_uri *base_uri,
               const char *syntax, const bad_object *bad)
{
  const char *object = bad->object;
  int expected_statements = 2;
  raptor_parser *parser;
  parse_result result = { 0, 0, 0 };
  char content[256];
  int rc;

  rc = raptor_snprintf(content, sizeof(content), "%s%s%s%s\n%s",
                       GOOD_LINE, BAD_PREFIX, object, bad->line_end,
                       GOOD_LINE);
  if(rc <= 0 || (size_t)rc >= sizeof(content))
    return 1;

  raptor_world_set_log_handler(world, &result, issue132_log_handler);
  parser = raptor_new_parser(world, syntax);
  if(!parser)
    return 1;
  raptor_parser_set_statement_handler(parser, &result,
                                      issue132_statement_handler);

  if(raptor_parser_parse_start(parser, base_uri) ||
     raptor_parser_parse_chunk(parser, (const unsigned char*)content,
                               strlen(content), 1)) {
    /* a bad line must not stop the parse */
    result.errors = -1;
  }
  raptor_free_parser(parser);
  raptor_world_set_log_handler(world, NULL, NULL);

  if(result.logged_trailing_input) {
    fprintf(stderr, "%s: error for %s included trailing input\n", syntax, object);
    return 1;
  }
  if(result.errors != 1 || result.statements != expected_statements) {
    fprintf(stderr,
            "%s: object %s gave %d errors and %d triples, expected 1 and %d\n",
            syntax, object, result.errors, result.statements,
            expected_statements);
    return 1;
  }
  return 0;
}

static void
issue132_ignore_log(void *user_data, raptor_log_message *message)
{
  (void)user_data;
  (void)message;
}

static int
issue132_term(raptor_world *world, const char *object)
{
  raptor_term *term;
  int failed = 0;

  raptor_world_set_log_handler(world, NULL, issue132_ignore_log);
  term = raptor_new_term_from_counted_string(world,
           (const unsigned char*)object, strlen(object));
  raptor_world_set_log_handler(world, NULL, NULL);

  if(term) {
    unsigned char *s = raptor_term_to_string(term);
    fprintf(stderr, "term %s parsed as %s, expected failure\n", object,
            s ? (const char*)s : "(null)");
    raptor_free_memory(s);
    raptor_free_term(term);
    failed = 1;
  }
  return failed;
}

int
main(int argc, char **argv)
{
  static const char * const syntaxes[] = { "ntriples", "nquads" };
  raptor_world *world;
  raptor_uri *base_uri = NULL;
  size_t i, j;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;
  base_uri = raptor_new_uri(world,
                            (const unsigned char*)"http://example.org/doc");
  if(!base_uri) {
    raptor_free_world(world);
    return 1;
  }

  for(i = 0; i < sizeof(bad_objects) / sizeof(bad_objects[0]); i++) {
    for(j = 0; j < sizeof(syntaxes) / sizeof(syntaxes[0]); j++)
      failures += issue132_parse(world, base_uri, syntaxes[j],
                                 &bad_objects[i]);
    failures += issue132_term(world, bad_objects[i].object);
  }

  raptor_free_uri(base_uri);
  raptor_free_world(world);

  return failures;
}
