/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue156.c - Raptor test for GitHub issue 156
 * Starting a serializer with its own base URI reads freed memory
 *
 * The locator of a serializer names its base URI but has no reference of
 * its own to give away.  An application can pass that URI to the next
 * start, or a filename that is part of its string, when the serializer
 * holds the only reference.
 *
 * Reading a released URI is only certain to be caught by a memory
 * checker such as AddressSanitizer.  The test makes it likely to be seen
 * without one by allocating other URIs after each start.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

/* The same length, so that one is likely to reuse the memory of another */
#define FIRST_URI "http://example.org/base1"
#define SECOND_URI "http://example.org/base2"
#define REUSE_URI "http://example.org/other"

#define OUTPUT_FILENAME "issue156-output.tmp"
#define BAD_FILENAME "issue156-no-such-directory/output.tmp"

static const char expected_document[] =
  "<http://example.org/s> <http://example.org/p> <http://example.org/o> .\n";

typedef enum {
  TO_STRING,
  TO_IOSTREAM,
  TO_FILE_HANDLE,
  TO_FILENAME
} target_type;

static const char * const target_names[] = {
  "string", "iostream", "file handle", "filename"
};

typedef struct {
  raptor_world *world;
  raptor_serializer *serializer;
  target_type target;
  /* destinations of the current document */
  void *string;
  raptor_iostream *iostream;
  FILE *fh;
} test_state;

static void
ignore_log_handler(void *user_data, raptor_log_message *message)
{
  (void)user_data;
  (void)message;
}

/* Start a document.  @filename is only used by TO_FILENAME and @uri only
 * by the others. */
static int
start_document(test_state *state, raptor_uri *uri, const char *filename)
{
  state->string = NULL;
  state->iostream = NULL;
  state->fh = NULL;

  switch(state->target) {
    case TO_STRING:
      return raptor_serializer_start_to_string(state->serializer, uri,
                                               &state->string, NULL);

    case TO_IOSTREAM:
      state->iostream = raptor_new_iostream_to_string(state->world,
                                                      &state->string, NULL,
                                                      NULL);
      return !state->iostream ||
             raptor_serializer_start_to_iostream(state->serializer, uri,
                                                 state->iostream);

    case TO_FILE_HANDLE:
      state->fh = fopen(OUTPUT_FILENAME, "wb");
      return !state->fh ||
             raptor_serializer_start_to_file_handle(state->serializer, uri,
                                                    state->fh);

    case TO_FILENAME:
      return raptor_serializer_start_to_filename(state->serializer, filename);
  }
  return 1;
}

static int
write_statement(test_state *state)
{
  raptor_statement statement;
  int rc;

  raptor_statement_init(&statement, state->world);
  statement.subject =
    raptor_new_term_from_uri_string(state->world,
                              (const unsigned char*)"http://example.org/s");
  statement.predicate =
    raptor_new_term_from_uri_string(state->world,
                              (const unsigned char*)"http://example.org/p");
  statement.object =
    raptor_new_term_from_uri_string(state->world,
                              (const unsigned char*)"http://example.org/o");
  rc = !statement.subject || !statement.predicate || !statement.object ||
       raptor_serializer_serialize_statement(state->serializer, &statement);
  raptor_statement_clear(&statement);
  return rc;
}

/* Write a statement, end the document and compare what was written */
static int
finish_document(test_state *state)
{
  char buffer[256];
  const char *document = NULL;
  int failed;

  failed = write_statement(state);
  if(raptor_serializer_serialize_end(state->serializer))
    failed = 1;

  if(state->iostream)
    raptor_free_iostream(state->iostream);
  state->iostream = NULL;
  if(state->fh && fclose(state->fh))
    failed = 1;
  state->fh = NULL;

  if(state->target == TO_FILE_HANDLE || state->target == TO_FILENAME) {
    FILE *fh = fopen(OUTPUT_FILENAME, "rb");
    if(fh) {
      size_t length = fread(buffer, 1, sizeof(buffer) - 1, fh);
      buffer[length] = '\0';
      document = buffer;
      fclose(fh);
    }
  } else
    document = (const char*)state->string;

  if(!document || strcmp(document, expected_document)) {
    fprintf(stderr, "document is '%s'\n", document ? document : "(missing)");
    failed = 1;
  }

  if(state->string)
    raptor_free_memory(state->string);
  state->string = NULL;
  return failed;
}

/* Check that the locator names a URI and that the URI can be used */
static int
check_locator(test_state *state, const char *expected)
{
  raptor_locator *locator = raptor_serializer_get_locator(state->serializer);
  raptor_uri *reuse[4];
  raptor_uri *uri;
  size_t i;
  int failed = 0;

  if(!expected) {
    if(locator->uri)
      fprintf(stderr, "locator has a URI after a start without one\n");
    return locator->uri != NULL;
  }

  if(!locator->uri) {
    fprintf(stderr, "locator has no URI\n");
    return 1;
  }

  /* Take the memory of the URI if it was released */
  for(i = 0; i < sizeof(reuse) / sizeof(reuse[0]); i++) {
    char string[sizeof(REUSE_URI)];

    strcpy(string, REUSE_URI);
    string[sizeof(string) - 2] = (char)('a' + i);
    reuse[i] = raptor_new_uri(state->world, (const unsigned char*)string);
  }

  if(strcmp((const char*)raptor_uri_as_string(locator->uri), expected)) {
    fprintf(stderr, "locator URI is '%s', expected '%s'\n",
            (const char*)raptor_uri_as_string(locator->uri), expected);
    failed = 1;
  } else {
    /* An empty relative URI resolves to the base URI */
    uri = raptor_new_uri_relative_to_base(state->world, locator->uri,
                                          (const unsigned char*)"");
    if(!uri || strcmp((const char*)raptor_uri_as_string(uri), expected)) {
      fprintf(stderr, "could not resolve against '%s'\n", expected);
      failed = 1;
    }
    if(uri)
      raptor_free_uri(uri);
  }

  for(i = 0; i < sizeof(reuse) / sizeof(reuse[0]); i++) {
    if(reuse[i])
      raptor_free_uri(reuse[i]);
  }
  return failed;
}

/* Write a document, checking the locator while it is open and after */
static int
check_document(test_state *state, raptor_uri *uri, const char *filename,
               const char *expected, const char *what)
{
  int failed;

  if(start_document(state, uri, filename)) {
    fprintf(stderr, "start failed\n");
    failed = 1;
    if(state->iostream)
      raptor_free_iostream(state->iostream);
    if(state->fh)
      fclose(state->fh);
    if(state->string)
      raptor_free_memory(state->string);
  } else {
    failed = check_locator(state, expected);
    failed |= finish_document(state);
    failed |= check_locator(state, expected);
  }

  if(failed)
    fprintf(stderr, "FAILED: %s: %s\n", target_names[(int)state->target],
            what);
  return failed;
}

/* Write a document with a URI that only the serializer refers to after */
static int
check_new_uri(test_state *state, const char *uri_string, const char *what)
{
  raptor_uri *uri = raptor_new_uri(state->world,
                                   (const unsigned char*)uri_string);
  int failed;

  if(!uri)
    return 1;

  if(start_document(state, uri, NULL)) {
    raptor_free_uri(uri);
    fprintf(stderr, "FAILED: %s: %s: start failed\n",
            target_names[(int)state->target], what);
    if(state->iostream)
      raptor_free_iostream(state->iostream);
    if(state->fh)
      fclose(state->fh);
    return 1;
  }
  raptor_free_uri(uri);

  failed = check_locator(state, uri_string);
  failed |= finish_document(state);
  failed |= check_locator(state, uri_string);
  if(failed)
    fprintf(stderr, "FAILED: %s: %s\n", target_names[(int)state->target],
            what);
  return failed;
}

static int
check_own_uri(test_state *state, const char *expected, const char *what)
{
  return check_document(state,
                        raptor_serializer_get_locator(state->serializer)->uri,
                        NULL, expected, what);
}

/* The starts that are given a base URI */
static int
test_uri_target(test_state *state)
{
  /* Stop at the first failure: the serializer may hold a released URI */
  return check_new_uri(state, FIRST_URI, "first URI") ||
         check_own_uri(state, FIRST_URI, "own URI") ||
         check_own_uri(state, FIRST_URI, "own URI again") ||
         check_new_uri(state, SECOND_URI, "different URI") ||
         check_own_uri(state, SECOND_URI, "own URI after a different one") ||
         check_document(state, NULL, NULL, NULL, "no URI after a URI") ||
         check_own_uri(state, NULL, "own missing URI") ||
         check_new_uri(state, FIRST_URI, "URI after no URI") ||
         check_own_uri(state, FIRST_URI, "own URI after no URI");
}

/* The start that makes the base URI from a filename */
static int
test_filename_target(test_state *state)
{
  raptor_locator *locator = raptor_serializer_get_locator(state->serializer);
  char *expected;
  char *bad_uri_string;
  char *filename;
  const char *own_filename;
  int failed;

  expected = (char*)raptor_uri_filename_to_uri_string(OUTPUT_FILENAME);
  bad_uri_string = (char*)raptor_uri_filename_to_uri_string(BAD_FILENAME);
  if(!expected || !bad_uri_string) {
    fprintf(stderr, "failed to make file URIs\n");
    failed = 1;
    goto tidy;
  }

  failed = check_document(state, NULL, OUTPUT_FILENAME, expected,
                          "first filename") ||
           check_document(state, NULL, OUTPUT_FILENAME, expected,
                          "same filename");

  if(!failed) {
    /* Where the path in the file URI is the filename as it is, with no
     * escapes or drive letter, it can be passed without a copy */
    filename = raptor_uri_uri_string_to_filename((const unsigned char*)expected);
    own_filename = (const char*)raptor_uri_as_string(locator->uri) +
                   strlen("file://");
    if(filename && !strcmp(filename, own_filename))
      failed = check_document(state, NULL, own_filename, expected,
                              "filename in own URI");
    if(filename)
      raptor_free_memory(filename);
  }

  if(!failed) {
    /* The base URI is replaced even if the file cannot be opened */
    raptor_world_set_log_handler(state->world, NULL, ignore_log_handler);
    if(!start_document(state, NULL, BAD_FILENAME)) {
      fprintf(stderr, "FAILED: filename: opened a file in no directory\n");
      failed = 1;
    } else
      failed = check_locator(state, bad_uri_string);
    raptor_world_set_log_handler(state->world, NULL, NULL);
  }

  if(!failed) {
    /* and it can be the base URI of the next document */
    state->target = TO_STRING;
    failed = check_own_uri(state, bad_uri_string, "own URI from a filename");
  }

  tidy:
  if(expected)
    raptor_free_memory(expected);
  if(bad_uri_string)
    raptor_free_memory(bad_uri_string);
  return failed;
}

int
main(int argc, char **argv)
{
  static const target_type targets[] = {
    TO_STRING, TO_IOSTREAM, TO_FILE_HANDLE, TO_FILENAME
  };
  raptor_world *world;
  size_t i;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;

  if(!raptor_world_is_serializer_name(world, "ntriples")) {
    fprintf(stderr, "skipped: the N-Triples serializer is not built\n");
    raptor_free_world(world);
    return 0;
  }

  for(i = 0; i < sizeof(targets) / sizeof(targets[0]); i++) {
    test_state state;

    memset(&state, 0, sizeof(state));
    state.world = world;
    state.target = targets[i];
    state.serializer = raptor_new_serializer(world, "ntriples");
    if(!state.serializer) {
      fprintf(stderr, "failed to create serializer\n");
      failures++;
      continue;
    }
    if(targets[i] == TO_FILENAME)
      failures += test_filename_target(&state);
    else
      failures += test_uri_target(&state);
    raptor_free_serializer(state.serializer);
  }

  remove(OUTPUT_FILENAME);
  raptor_free_world(world);

  return failures;
}
