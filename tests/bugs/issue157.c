/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue157.c - Raptor test for GitHub issue 157
 * Parser locator keeps a file name after the file parse that used it
 *
 * The file name in a parser's locator belongs to the caller of
 * raptor_parser_parse_file_stream(), which raptor_parser_parse_file()
 * is one of.  The locator must have the name while the file is parsed
 * and must not have it once the call returns, including when the call
 * fails to start the parser.
 *
 * The parser is then used again for content with no URI, since a
 * locator is formatted from its file name only when it has no URI.
 *
 * The test writes a file in the current directory and removes it.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define TEST_FILE "raptor_issue157_test.nt"

#define BAD_LINE "this is not N-Triples\n"

/* The error is on line 2 */
static const char file_content[] =
  "<http://example.org/s> <http://example.org/p> <http://example.org/o> .\n"
  BAD_LINE;

typedef struct {
  const char *name;
  /* URI that the locator must have, or NULL for none */
  const char *uri_string;
  /* non-0 if the locator must have the name of the test file */
  int has_file;
  int errors;
  int failures;
} parse_result;

static void
issue157_check_locator(parse_result *result, raptor_locator *locator)
{
  char buffer[4096];
  const char *expected = NULL;
  const char *file;
  int rc;

  if(!locator) {
    fprintf(stderr, "%s: no locator\n", result->name);
    result->failures++;
    return;
  }

  /* Format first: this reads the characters of the file name */
  buffer[0] = '\0';
  rc = raptor_locator_format(buffer, sizeof(buffer), locator);
  if(result->uri_string)
    expected = result->uri_string;
  else if(result->has_file)
    expected = "file ";

  if(expected) {
    if(rc || !strstr(buffer, expected) || !strstr(buffer, TEST_FILE)) {
      fprintf(stderr, "%s: formatting the locator returned %d, '%s'\n",
              result->name, rc, buffer);
      result->failures++;
    }
  } else if(rc >= 0) {
    /* The text may be from released memory so it is not printed */
    fprintf(stderr, "%s: locator with no URI or file name was formatted\n",
            result->name);
    result->failures++;
  }

  file = raptor_locator_file(locator);
  if(result->has_file) {
    if(!file || !strstr(file, TEST_FILE)) {
      fprintf(stderr, "%s: locator file name is '%s'\n", result->name,
              file ? file : "(null)");
      result->failures++;
    }
  } else if(file) {
    fprintf(stderr, "%s: locator still has a file name\n", result->name);
    result->failures++;
  }
}

static void
issue157_log_handler(void *user_data, raptor_log_message *message)
{
  parse_result *result = (parse_result*)user_data;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR) {
    result->errors++;
    issue157_check_locator(result, message->locator);
  }
}

static void
issue157_begin(raptor_world *world, parse_result *result, const char *name,
               const char *uri_string, int has_file)
{
  result->name = name;
  result->uri_string = uri_string;
  result->has_file = has_file;
  result->errors = 0;
  result->failures = 0;
  raptor_world_set_log_handler(world, result, issue157_log_handler);
}

static int
issue157_end(raptor_world *world, parse_result *result)
{
  raptor_world_set_log_handler(world, NULL, NULL);
  if(!result->errors) {
    fprintf(stderr, "%s: no error was reported\n", result->name);
    result->failures++;
  }
  return result->failures;
}

/* Check the locator that the application can get between parses */
static int
issue157_check_after(raptor_parser *parser, const char *name)
{
  const char *file = raptor_locator_file(raptor_parser_get_locator(parser));
  if(file) {
    fprintf(stderr, "%s: locator has a file name after the call returned\n",
            name);
    return 1;
  }
  return 0;
}

/* Use the parser again for content that has no URI and no file name */
static int
issue157_reuse(raptor_world *world, raptor_parser *parser, const char *name)
{
  parse_result result;

  issue157_begin(world, &result, name, NULL, 0);
  if(raptor_parser_parse_start(parser, NULL)) {
    fprintf(stderr, "%s: failed to start\n", name);
    result.failures++;
  } else
    /* The error is expected, so the parse status is not checked */
    (void)raptor_parser_parse_chunk(parser, (const unsigned char*)BAD_LINE,
                                    strlen(BAD_LINE), 1);
  return issue157_end(world, &result);
}

/* raptor_parser_parse_file() makes and frees the file name itself */
static int
issue157_parse_file(raptor_world *world)
{
  parse_result result;
  raptor_parser *parser = NULL;
  raptor_uri *uri = NULL;
  unsigned char *uri_string;
  int failures = 1;

  uri_string = raptor_uri_filename_to_uri_string(TEST_FILE);
  if(!uri_string)
    return 1;
  uri = raptor_new_uri(world, uri_string);
  parser = raptor_new_parser(world, "ntriples");
  if(!uri || !parser)
    goto tidy;

  issue157_begin(world, &result, "parse_file", (const char*)uri_string, 1);
  (void)raptor_parser_parse_file(parser, uri, NULL);
  failures = issue157_end(world, &result);
  raptor_free_uri(uri);
  uri = NULL;

  failures += issue157_check_after(parser, "parse_file");
  failures += issue157_reuse(world, parser, "reuse after parse_file");

  tidy:
  if(parser)
    raptor_free_parser(parser);
  if(uri)
    raptor_free_uri(uri);
  raptor_free_memory(uri_string);
  return failures;
}

/* Parse the test file as a stream with a file name that is then freed.
 * The parse has no base URI, so it fails to start if @needs_base is set.
 */
static int
issue157_parse_file_stream(raptor_world *world, const char *syntax,
                           int needs_base)
{
  parse_result result;
  raptor_parser *parser;
  FILE *stream = NULL;
  char *filename = NULL;
  int failures = 1;
  int rc;

  parser = raptor_new_parser(world, syntax);
  filename = (char*)raptor_alloc_memory(sizeof(TEST_FILE));
  stream = fopen(TEST_FILE, "rb");
  if(!parser || !filename || !stream) {
    fprintf(stderr, "%s: failed to set up the stream parse\n", syntax);
    goto tidy;
  }
  memcpy(filename, TEST_FILE, sizeof(TEST_FILE));

  issue157_begin(world, &result, syntax, NULL, 1);
  rc = raptor_parser_parse_file_stream(parser, stream, filename, NULL);
  failures = issue157_end(world, &result);
  if(needs_base && rc >= 0) {
    fprintf(stderr, "%s: parse with no base URI returned %d\n", syntax, rc);
    failures++;
  }
  raptor_free_memory(filename);
  filename = NULL;

  failures += issue157_check_after(parser, syntax);

  /* There is nothing to parse without a stream */
  if(!raptor_parser_parse_file_stream(parser, NULL, TEST_FILE, NULL)) {
    fprintf(stderr, "%s: parse with no stream succeeded\n", syntax);
    failures++;
  }
  failures += issue157_check_after(parser, "NULL stream");

  if(!needs_base)
    failures += issue157_reuse(world, parser, "reuse after parse_file_stream");

  tidy:
  if(stream)
    fclose(stream);
  if(filename)
    raptor_free_memory(filename);
  if(parser)
    raptor_free_parser(parser);
  return failures;
}

static int
issue157_write_file(void)
{
  size_t len = strlen(file_content);
  FILE *stream = fopen(TEST_FILE, "wb");
  int rc;

  if(!stream)
    return 1;
  rc = (fwrite(file_content, 1, len, stream) != len);
  if(fclose(stream))
    rc = 1;
  return rc;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;

  if(issue157_write_file()) {
    fprintf(stderr, "Failed to write %s\n", TEST_FILE);
    failures++;
  } else {
    failures += issue157_parse_file(world);
    failures += issue157_parse_file_stream(world, "ntriples", 0);
    /* This test is only built with N-Triples; RDF/XML is optional */
    if(raptor_world_is_parser_name(world, "rdfxml"))
      failures += issue157_parse_file_stream(world, "rdfxml", 1);
  }
  if(remove(TEST_FILE)) {
    fprintf(stderr, "Failed to remove %s\n", TEST_FILE);
    failures++;
  }

  raptor_free_world(world);

  return failures;
}
