/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue148.c - Raptor test for GitHub issue 148
 * Parser locator points to a URI released by a Turtle base directive
 *
 * The locator given to a log handler names the document URI passed to
 * raptor_parser_parse_start().  It must stay valid, and must not change,
 * when the document replaces the base URI and the application has
 * already released its own reference to the document URI.
 *
 * Each parser is started twice with different document URIs, so that
 * replacing the locator URI at the next start is covered too.
 *
 * Reading a released URI is only certain to be caught by a memory
 * checker such as AddressSanitizer.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

typedef struct {
  /* document URI that the locator must name */
  const char *uri_string;
  int errors;
  int failures;
} parse_result;

/* Read the locator in the ways that a log handler can */
static void
issue148_check_locator(parse_result *result, raptor_locator *locator)
{
  char buffer[256];
  const char *uri_string;

  if(!locator || !locator->uri) {
    fprintf(stderr, "%s: error has no locator URI\n", result->uri_string);
    result->failures++;
    return;
  }

  uri_string = raptor_locator_uri(locator);
  if(!uri_string || strcmp(uri_string, result->uri_string)) {
    fprintf(stderr, "%s: locator URI is '%s'\n", result->uri_string,
            uri_string ? uri_string : "(null)");
    result->failures++;
  }

  if(raptor_locator_format(buffer, sizeof(buffer), locator) ||
     !strstr(buffer, result->uri_string)) {
    fprintf(stderr, "%s: formatted locator does not name the document\n",
            result->uri_string);
    result->failures++;
  }
}

static void
issue148_log_handler(void *user_data, raptor_log_message *message)
{
  parse_result *result = (parse_result*)user_data;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR) {
    result->errors++;
    issue148_check_locator(result, message->locator);
  }
}

/* Each document replaces the base twice, then uses an undeclared prefix */
static const char * const documents[] = {
  "@base <http://example.org/base1/> .\n"
  "@base <base2/> .\n"
  "<s> <p> <o> .\n"
  "undeclared:s <p> <o> .\n",

  "BASE <http://example.org/base1/>\n"
  "BASE <base2/>\n"
  "<s> <p> <o> .\n"
  "undeclared:s <p> <o> .\n"
};

static const char * const document_uris[] = {
  "http://example.org/first-document",
  "http://example.org/second-document"
};

static int
issue148_parse(raptor_world *world, raptor_parser *parser,
               const char *syntax, const char *document,
               const char *uri_string)
{
  parse_result result = { NULL, 0, 0 };
  raptor_uri *uri;
  int rc;

  result.uri_string = uri_string;

  uri = raptor_new_uri(world, (const unsigned char*)uri_string);
  if(!uri)
    return 1;

  raptor_world_set_log_handler(world, &result, issue148_log_handler);
  rc = raptor_parser_parse_start(parser, uri);
  /* The parser now holds the only references to the document URI */
  raptor_free_uri(uri);

  if(rc) {
    fprintf(stderr, "%s %s: failed to start\n", syntax, uri_string);
    result.failures++;
  } else {
    /* The error is expected, so the parse status is not checked */
    (void)raptor_parser_parse_chunk(parser, (const unsigned char*)document,
                                    strlen(document), 1);
    if(!result.errors) {
      fprintf(stderr, "%s %s: no error was reported\n", syntax, uri_string);
      result.failures++;
    }
    /* The locator is also available between documents */
    issue148_check_locator(&result, raptor_parser_get_locator(parser));
  }
  raptor_world_set_log_handler(world, NULL, NULL);

  return result.failures;
}

int
main(int argc, char **argv)
{
  static const char * const syntaxes[] = { "turtle", "trig" };
  raptor_world *world;
  size_t i, j, k;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;

  for(i = 0; i < sizeof(syntaxes) / sizeof(syntaxes[0]); i++) {
    /* This test is only built with Turtle; TriG is optional */
    if(i > 0 && !raptor_world_is_parser_name(world, syntaxes[i]))
      continue;

    for(j = 0; j < sizeof(documents) / sizeof(documents[0]); j++) {
      raptor_parser *parser = raptor_new_parser(world, syntaxes[i]);
      if(!parser) {
        fprintf(stderr, "%s: failed to create parser\n", syntaxes[i]);
        failures++;
        continue;
      }
      for(k = 0; k < sizeof(document_uris) / sizeof(document_uris[0]); k++)
        failures += issue148_parse(world, parser, syntaxes[i], documents[j],
                                   document_uris[k]);
      raptor_free_parser(parser);
    }
  }

  raptor_free_world(world);

  return failures;
}
