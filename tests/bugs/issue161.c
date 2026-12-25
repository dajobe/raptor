/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue161.c - Raptor test for GitHub issue 161
 * raptor_parser_parse_iostream() omits the final chunk when the content
 * is a multiple of the buffer size
 *
 * Content must give the same statements and errors at every length around
 * a multiple of the read buffer size.  A string iostream is at EOF after
 * the last byte is read; a file handle is only after another read.  A read
 * error must be returned as a failure.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>

#include "raptor2.h"
#include "raptor_internal.h"

#define SUBJECT_PREDICATE "<http://example.org/s> <http://example.org/p>"
#define RDFXML_START \
  "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"" \
  " xmlns:e=\"http://example.org/\">" \
  "<rdf:Description rdf:about=\"http://example.org/s\"><e:p>o</e:p>" \
  "</rdf:Description>"

/* Spaces are inserted between start and end to make the length wanted */
static const struct {
  const char *syntax;
  const char *start;
  const char *end;
  int statements;
  int is_error;
} tests[] = {
  /* No newline at the end, so the statement is found at end of content */
  { "ntriples", SUBJECT_PREDICATE, "\"o\" .", 1, 0 },
  { "turtle", SUBJECT_PREDICATE, "\"o\" .", 1, 0 },
  { "rdfxml", RDFXML_START, "</rdf:RDF>", 1, 0 },
  /* Truncated */
  { "ntriples", SUBJECT_PREDICATE, "\"o", 0, 1 },
  { "turtle", SUBJECT_PREDICATE, "\"o\"", 0, 1 },
  { "rdfxml", RDFXML_START, "</rdf:RDF", 1, 1 },
  { NULL, NULL, NULL, 0, 0 }
};


static void
issue161_statement_handler(void *user_data, raptor_statement *statement)
{
  (void)statement;
  (*(int*)user_data)++;
}


static void
issue161_log_handler(void *user_data, raptor_log_message *message)
{
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR)
    (*(int*)user_data)++;
}


/* Parse and free @iostr.  Returns non-0 if the result is not as expected */
static int
issue161_parse(raptor_world *world, const char *syntax, raptor_iostream *iostr,
               const char *label, size_t len, int statements, int is_error)
{
  raptor_parser *parser = raptor_new_parser(world, syntax);
  raptor_uri *base_uri;
  int seen = 0;
  int errors = 0;
  int failed = 1;
  int rc;

  base_uri = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  if(!iostr || !parser || !base_uri) {
    fprintf(stderr, "%s %s: failed to set up the parse\n", syntax, label);
    goto tidy;
  }

  raptor_world_set_log_handler(world, &errors, issue161_log_handler);
  raptor_parser_set_statement_handler(parser, &seen,
                                      issue161_statement_handler);
  rc = raptor_parser_parse_iostream(parser, iostr, base_uri);
  raptor_world_set_log_handler(world, NULL, NULL);

  failed = (seen != statements || (rc || errors) != is_error);
  if(failed)
    fprintf(stderr,
            "%s %s: %d bytes returned %d with %d statements and %d errors, "
            "expected %d statements and %s\n",
            syntax, label, (int)len, rc, seen, errors, statements,
            is_error ? "an error" : "no error");

  tidy:
  if(base_uri)
    raptor_free_uri(base_uri);
  if(parser)
    raptor_free_parser(parser);
  if(iostr)
    raptor_free_iostream(iostr);
  return failed;
}


/* Parse @content from a string and from a file handle */
static int
issue161_parse_both(raptor_world *world, const char *syntax, char *content,
                    size_t len, int statements, int is_error)
{
  FILE *handle;
  int failures;

  failures = issue161_parse(world, syntax,
                            raptor_new_iostream_from_string(world, content, len),
                            "string", len, statements, is_error);

  handle = tmpfile();
  if(!handle || fwrite(content, 1, len, handle) != len) {
    fprintf(stderr, "Failed to write a temporary file\n");
    failures++;
  } else {
    rewind(handle);
    failures += issue161_parse(world, syntax,
                               raptor_new_iostream_from_file_handle(world, handle),
                               "file handle", len, statements, is_error);
  }
  if(handle)
    fclose(handle);
  return failures;
}


static int
issue161_failing_read_bytes(void *user_data, void *ptr, size_t size,
                            size_t nmemb)
{
  (void)user_data;
  (void)ptr;
  (void)size;
  (void)nmemb;
  return -1;
}


static int
issue161_failing_read_eof(void *user_data)
{
  (void)user_data;
  return 0;
}


static const raptor_iostream_handler issue161_failing_handler = {
  /* .version     = */ 2,
  /* .init        = */ NULL,
  /* .finish      = */ NULL,
  /* .write_byte  = */ NULL,
  /* .write_bytes = */ NULL,
  /* .write_end   = */ NULL,
  /* .read_bytes  = */ issue161_failing_read_bytes,
  /* .read_eof    = */ issue161_failing_read_eof
};


int
main(int argc, char **argv)
{
  static char content[2 * RAPTOR_READ_BUFFER_SIZE + 2];
  raptor_world *world;
  int failures = 0;
  int i;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;

  for(i = 0; tests[i].syntax; i++) {
    size_t start_len = strlen(tests[i].start);
    size_t end_len = strlen(tests[i].end);
    int buffers;

    if(!raptor_world_is_parser_name(world, tests[i].syntax))
      continue;

    for(buffers = 1; buffers <= 2; buffers++) {
      size_t size = RAPTOR_GOOD_CAST(size_t, buffers) * RAPTOR_READ_BUFFER_SIZE;
      size_t len;

      for(len = size - 1; len <= size + 1; len++) {
        memset(content, ' ', len);
        memcpy(content, tests[i].start, start_len);
        memcpy(content + len - end_len, tests[i].end, end_len);
        failures += issue161_parse_both(world, tests[i].syntax, content, len,
                                        tests[i].statements, tests[i].is_error);
      }
    }

    failures += issue161_parse(world, tests[i].syntax,
                               raptor_new_iostream_from_handler(world, NULL,
                                                                &issue161_failing_handler),
                               "read error", 0, 0, 1);
  }

  /* Empty content is a Turtle document but not an XML one */
  if(raptor_world_is_parser_name(world, "turtle"))
    failures += issue161_parse_both(world, "turtle", content, 0, 0, 0);
  if(raptor_world_is_parser_name(world, "rdfxml"))
    failures += issue161_parse_both(world, "rdfxml", content, 0, 0, 1);

  raptor_free_world(world);

  return failures;
}
