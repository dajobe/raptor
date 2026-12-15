/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue135.c - Raptor test for GitHub issue 135
 * N-Triples unterminated string swallows the following line
 *
 * A raw CR or LF always ends an N-Triples or N-Quads line, even inside
 * an open string or after a backslash.  A line with an unterminated
 * string must log one error on that line and leave the lines after it
 * alone.  A quote character in a comment must not join lines either.
 *
 * Each input is parsed in one chunk and again one byte at a time, so
 * line ends that cross chunk boundaries are covered too.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

typedef struct {
  int errors;
  int error_line;
  int statements;
} parse_result;

static void
issue135_log_handler(void *user_data, raptor_log_message *message)
{
  parse_result *result = (parse_result*)user_data;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR) {
    result->errors++;
    if(result->errors == 1)
      result->error_line = message->locator ? message->locator->line : -1;
  }
}

static void
issue135_statement_handler(void *user_data, raptor_statement *statement)
{
  parse_result *result = (parse_result*)user_data;
  (void)statement;
  result->statements++;
}

#define TRIPLE_START "<http://example.org/s> <http://example.org/p> "
#define GOOD_LINES TRIPLE_START "\"two\" .\n" TRIPLE_START "\"three\" .\n"

typedef struct {
  const char *name;
  /* the first line, with its line end; GOOD_LINES follow it */
  const char *first_line;
  int errors;
  int statements;
} test_case;

static const test_case test_cases[] = {
  { "unterminated string, LF",
    TRIPLE_START "\"one\n", 1, 2 },
  { "unterminated string, CR",
    TRIPLE_START "\"one\r", 1, 2 },
  { "unterminated string, CR LF",
    TRIPLE_START "\"one\r\n", 1, 2 },
  { "backslash before LF",
    TRIPLE_START "\"one\\\n", 1, 2 },
  { "apostrophe in a comment",
    TRIPLE_START "\"one\" . # don't\n", 0, 3 },
  { "double quote in a comment",
    TRIPLE_START "\"one\" . # say \"hi\n", 0, 3 },
  { "comment line with a quote",
    "# it's\n", 0, 2 }
};

static int
issue135_parse(raptor_world *world, raptor_uri *base_uri,
               const char *syntax, const test_case *test, int bytewise)
{
  raptor_parser *parser;
  parse_result result = { 0, 0, 0 };
  char content[256];
  size_t len;
  size_t i;
  int rc;

  rc = raptor_snprintf(content, sizeof(content), "%s%s",
                       test->first_line, GOOD_LINES);
  if(rc <= 0 || (size_t)rc >= sizeof(content))
    return 1;
  len = (size_t)rc;

  raptor_world_set_log_handler(world, &result, issue135_log_handler);
  parser = raptor_new_parser(world, syntax);
  if(!parser)
    return 1;
  raptor_parser_set_statement_handler(parser, &result,
                                      issue135_statement_handler);

  rc = raptor_parser_parse_start(parser, base_uri);
  if(!rc) {
    if(bytewise) {
      for(i = 0; !rc && i < len; i++)
        rc = raptor_parser_parse_chunk(parser,
                                       (const unsigned char*)content + i, 1,
                                       (i + 1 == len));
    } else
      rc = raptor_parser_parse_chunk(parser, (const unsigned char*)content,
                                     len, 1);
  }
  raptor_free_parser(parser);
  raptor_world_set_log_handler(world, NULL, NULL);

  /* a bad line must not stop the parse */
  if(rc || result.errors != test->errors ||
     result.statements != test->statements ||
     (test->errors && result.error_line != 1)) {
    fprintf(stderr,
            "%s %s%s: rc %d, %d errors (first on line %d) and %d triples,"
            " expected %d errors on line 1 and %d triples\n",
            syntax, test->name, bytewise ? " (bytewise)" : "", rc,
            result.errors, result.error_line, result.statements,
            test->errors, test->statements);
    return 1;
  }
  return 0;
}

int
main(int argc, char **argv)
{
  static const char * const syntaxes[] = { "ntriples", "nquads" };
  raptor_world *world;
  raptor_uri *base_uri = NULL;
  size_t i, j;
  int bytewise;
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

  for(i = 0; i < sizeof(test_cases) / sizeof(test_cases[0]); i++)
    for(j = 0; j < sizeof(syntaxes) / sizeof(syntaxes[0]); j++)
      for(bytewise = 0; bytewise < 2; bytewise++)
        failures += issue135_parse(world, base_uri, syntaxes[j],
                                   &test_cases[i], bytewise);

  raptor_free_uri(base_uri);
  raptor_free_world(world);

  return failures;
}
