/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue164.c - Raptor test for GitHub issue 164
 * raptor_parser_get_name() crashes on a guess parser before a syntax is chosen
 *
 * A guess parser does not create its underlying syntax parser until the
 * first content chunk is parsed.  Before then, both
 * raptor_parser_get_description() and raptor_parser_get_name() must
 * report "guess", and afterwards they must report the guessed syntax.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define DOCUMENT_URI "http://example.org/doc.nt"

static const char ntriples_content[] =
  "<http://example.org/s> <http://example.org/p> <http://example.org/o> .\n";

static void
issue164_statement_handler(void *user_data, raptor_statement *statement)
{
  (void)statement;
  (*(int*)user_data)++;
}

static int
check_parser_identity(raptor_parser *parser, const char *stage,
                      const char *expected)
{
  const raptor_syntax_description *desc;
  const char *name;
  int failures = 0;

  desc = raptor_parser_get_description(parser);
  if(!desc || !desc->names || !desc->names[0]) {
    fprintf(stderr, "%s: parser description has no name (expected '%s')\n",
            stage, expected);
    failures++;
  } else if(strcmp(desc->names[0], expected)) {
    fprintf(stderr, "%s: parser description name is '%s', expected '%s'\n",
            stage, desc->names[0], expected);
    failures++;
  }

  name = raptor_parser_get_name(parser);
  if(!name) {
    fprintf(stderr, "%s: parser name is NULL, expected '%s'\n",
            stage, expected);
    failures++;
  } else if(strcmp(name, expected)) {
    fprintf(stderr, "%s: parser name is '%s', expected '%s'\n",
            stage, name, expected);
    failures++;
  }

  return failures;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  raptor_uri *base_uri = NULL;
  raptor_parser *unused_parser = NULL;
  raptor_parser *parser = NULL;
  int statements = 0;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world)) {
    fprintf(stderr, "Failed to create or open raptor world\n");
    return 1;
  }

  /* Freeing a guess parser that was never used */
  unused_parser = raptor_new_parser(world, "guess");
  if(!unused_parser) {
    fprintf(stderr, "Failed to create unused guess parser\n");
    failures++;
    goto tidy;
  }
  raptor_free_parser(unused_parser);
  unused_parser = NULL;

  base_uri = raptor_new_uri(world, (const unsigned char*)DOCUMENT_URI);
  parser = raptor_new_parser(world, "guess");
  if(!base_uri || !parser) {
    fprintf(stderr, "Failed to create base URI or guess parser\n");
    failures++;
    goto tidy;
  }

  /* Before any parsing */
  failures += check_parser_identity(parser, "new guess parser", "guess");

  /* After parse_start() but before any content */
  raptor_parser_set_statement_handler(parser, &statements,
                                      issue164_statement_handler);
  if(raptor_parser_parse_start(parser, base_uri)) {
    fprintf(stderr, "Failed to start guess parser\n");
    failures++;
    goto tidy;
  }
  failures += check_parser_identity(parser, "after parse_start", "guess");

  /* After parsing a small N-Triples document */
  if(raptor_parser_parse_chunk(parser, (const unsigned char*)ntriples_content,
                               strlen(ntriples_content), 1)) {
    fprintf(stderr, "Failed to parse N-Triples document with guess parser\n");
    failures++;
    goto tidy;
  }
  if(statements != 1) {
    fprintf(stderr, "Expected 1 statement, got %d\n", statements);
    failures++;
  }
  failures += check_parser_identity(parser, "after parsing", "ntriples");

  tidy:
  if(parser)
    raptor_free_parser(parser);
  if(unused_parser)
    raptor_free_parser(unused_parser);
  if(base_uri)
    raptor_free_uri(base_uri);
  raptor_free_world(world);

  return failures;
}
