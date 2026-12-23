/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * serializer.c - Fault injection tests of the serializer lifecycle
 *
 * Copyright (C) 2026, Dave Beckett https://www.dajobe.org/
 *
 * This package is Free Software and part of Redland http://librdf.org/
 *
 * It is licensed under the following three licenses as alternatives:
 *   1. GNU Lesser General Public License (LGPL) V2.1 or any newer version
 *   2. GNU General Public License (GPL) V2 or any newer version
 *   3. Apache License, V2.0 or any newer version
 *
 * You may not use this file except in compliance with at least one of
 * the above three licenses.
 *
 * See LICENSE.html or LICENSE.txt at the top of this package for the
 * complete terms and further detail along with the license texts for
 * the licenses in COPYING.LIB, COPYING and LICENSE-2.0.txt respectively.
 *
 */

#include "faults.h"


/* Reserve a file in the current directory for a test that serializes to
 * a file name, storing its name in the 40 bytes at @name.  Creating it
 * exclusively never takes over a file that is already there, and gives
 * tests that run at the same time different names.  The caller removes
 * the file. */
static int
reserve_file(char* name)
{
  int n;
  for(n = 0; n < 100; n++) {
    FILE* fh;
    sprintf(name, "raptor_faults_test.%d.tmp", n);
    fh = fopen(name, "wx");
    if(fh) {
      fclose(fh);
      return 0;
    }
  }
  fprintf(stderr, "No temporary file could be reserved\n");
  return 1;
}


/* A serializer that owns its stream must release it when starting fails,
 * since the caller then has no reason to call serialize_end().  Valgrind
 * checks the release; the string must not be handed over either, whatever
 * the caller's variables held before.  A stream that the caller owns is
 * forgotten instead, so the caller can destroy it at once: Valgrind checks
 * that the flush afterwards does not look at it.  Starting to a file also
 * depends on making the base URI from its name. */
static int
test_start(raptor_world* world)
{
  char filename[40];
  raptor_uri* base;
  int failed;
  int mode;

  if(!raptor_world_is_serializer_name(world, "turtle"))
    return 0;
  base = raptor_new_uri(world, (const unsigned char*)"http://example.org/s");
  failed = !base;
  if(reserve_file(filename)) {
    if(base)
      raptor_free_uri(base);
    return 1;
  }

  for(mode = 0; mode < 3 && !failed; mode++) {
    int index;

    for(index = 1; !failed; index++) {
      raptor_serializer* ser = raptor_new_serializer(world, "turtle");
      raptor_iostream* io = NULL;
      char sentinel = 0;
      void* output = &sentinel;
      size_t length = 99;
      int rc;

      if(mode == 1)
        io = raptor_new_iostream_to_sink(world);
      if(!ser || (mode == 1 && !io)) {
        if(ser)
          raptor_free_serializer(ser);
        failed = 1;
        break;
      }
      logs = injected = 0;
      remaining = index;
      if(mode == 0)
        rc = raptor_serializer_start_to_string(ser, base, &output, &length);
      else if(mode == 1)
        rc = raptor_serializer_start_to_iostream(ser, base, io);
      else
        rc = raptor_serializer_start_to_filename(ser, filename);
      remaining = 0;
      failed = logs || !!rc != injected ||
               (rc && raptor_serializer_get_iostream(ser)) ||
               (rc && mode == 0 && (output || length));
      if(rc) {
        if(io) {
          raptor_free_iostream(io);
          io = NULL;
        }
        if(!raptor_serializer_flush(ser))
          failed = 1;
      } else if(raptor_serializer_serialize_end(ser))
        failed = 1;
      raptor_free_serializer(ser);
      if(io)
        raptor_free_iostream(io);
      if(output && output != &sentinel)
        raptor_free_memory(output);
      if(failed)
        fprintf(stderr, "Serializer start mode %d allocation %d failed (rc %d)\n",
                mode, index, rc);
      if(!injected) {
        if(index == 1)
          failed = 1;
        break;
      }
    }
  }
  remove(filename);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* A document that was started and never ended is abandoned when the
 * serializer starts another one or is destroyed.  The serializer owns
 * the stream of a document started to a string or to a file name and
 * must release it then, which Valgrind checks.  An abandoned string
 * document hands nothing over, whatever the caller's variables held,
 * since its caller is not waiting for a string. */
static int
test_abandon(raptor_world* world)
{
  char filename[40];
  char sentinel = 0;
  void* first = &sentinel;
  size_t first_length = 99;
  void* second = NULL;
  size_t second_length = 0;
  void* third = &sentinel;
  size_t third_length = 99;
  raptor_statement* statement;
  raptor_serializer* ser;
  int failed = 1;

  if(!raptor_world_is_serializer_name(world, "ntriples"))
    return 0;
  if(reserve_file(filename))
    return 1;
  statement = new_test_statement(world);
  ser = raptor_new_serializer(world, "ntriples");
  logs = injected = 0;
  if(statement && ser) {
    failed = raptor_serializer_start_to_string(ser, NULL, &first, &first_length) ||
             raptor_serializer_serialize_statement(ser, statement) ||
             raptor_serializer_start_to_string(ser, NULL, &second, &second_length) ||
             first || first_length ||
             raptor_serializer_serialize_statement(ser, statement) ||
             raptor_serializer_serialize_end(ser) ||
             !second || !second_length || first || first_length ||
             raptor_serializer_start_to_filename(ser, filename) ||
             raptor_serializer_serialize_statement(ser, statement) ||
             raptor_serializer_start_to_filename(ser, filename) ||
             raptor_serializer_serialize_statement(ser, statement) ||
             raptor_serializer_serialize_end(ser) ||
             raptor_serializer_start_to_string(ser, NULL, &third, &third_length) ||
             raptor_serializer_serialize_statement(ser, statement) ||
             logs;
  }
  if(ser)
    raptor_free_serializer(ser);
  if(third || third_length)
    failed = 1;
  if(first && first != &sentinel)
    raptor_free_memory(first);
  if(second)
    raptor_free_memory(second);
  if(third && third != &sentinel)
    raptor_free_memory(third);
  if(statement)
    raptor_free_statement(statement);
  remove(filename);
  return failed;
}


/* The stream of a document started to a string belongs to the
 * serializer, which destroys it with the document.  Offered back as the
 * caller's stream for another document it must be refused, and the
 * document it belongs to must carry on to its end. */
static int
test_own_stream(raptor_world* world)
{
  void* output = NULL;
  size_t length = 0;
  raptor_statement* statement;
  raptor_serializer* ser;
  int failed = 1;

  if(!raptor_world_is_serializer_name(world, "ntriples"))
    return 0;
  statement = new_test_statement(world);
  ser = raptor_new_serializer(world, "ntriples");
  logs = injected = 0;
  if(statement && ser &&
     !raptor_serializer_start_to_string(ser, NULL, &output, &length)) {
    raptor_iostream* io = raptor_serializer_get_iostream(ser);
    failed = !io || !raptor_serializer_start_to_iostream(ser, NULL, io) ||
             raptor_serializer_get_iostream(ser) != io ||
             raptor_serializer_serialize_statement(ser, statement) ||
             raptor_serializer_serialize_end(ser) ||
             !output || !length || logs;
  }
  if(ser)
    raptor_free_serializer(ser);
  if(output)
    raptor_free_memory(output);
  if(statement)
    raptor_free_statement(statement);
  return failed;
}


/* A serializer whose start writes a header without checking each write
 * must still report a start that lost some of it. */
static int
test_start_header(raptor_world* world)
{
  static const raptor_iostream_handler handler = {
    2, NULL, NULL, fail_write_byte, fail_write_bytes, NULL, NULL, NULL
  };
  raptor_serializer* ser;
  raptor_iostream* io;
  int failed = 1;

  if(!raptor_world_is_serializer_name(world, "html"))
    return 0;
  ser = raptor_new_serializer(world, "html");
  io = raptor_new_iostream_from_handler(world, NULL, &handler);
  logs = injected = 0;
  if(ser && io) {
    writes_remaining = 1;
    failed = !raptor_serializer_start_to_iostream(ser, NULL, io) || !injected ||
             logs || raptor_serializer_get_iostream(ser);
    writes_remaining = 0;
  }
  if(ser)
    raptor_free_serializer(ser);
  if(io)
    raptor_free_iostream(io);
  return failed;
}


/* The block handler accepts everything but there is no byte handler, so
 * the single characters that the writers send are lost.  The serializer
 * must not report such output as complete. */
static int
test_block_stream(raptor_world* world)
{
  static const raptor_iostream_handler handler = {
    2, NULL, NULL, NULL, fail_write_bytes, NULL, NULL, NULL
  };
  raptor_statement* statement;
  raptor_serializer* ser;
  raptor_iostream* io;
  int failed = 1;

  if(!raptor_world_is_serializer_name(world, "rdfxml"))
    return 0;
  statement = new_test_statement(world);
  ser = raptor_new_serializer(world, "rdfxml");
  io = raptor_new_iostream_from_handler(world, NULL, &handler);
  logs = injected = 0;
  if(statement && ser && io) {
    /* Where the loss is first noticed depends on what the start writes */
    if(raptor_serializer_start_to_iostream(ser, NULL, io))
      failed = logs;
    else {
      raptor_serializer_serialize_statement(ser, statement);
      failed = !raptor_serializer_serialize_end(ser) || logs;
    }
  }
  if(ser)
    raptor_free_serializer(ser);
  if(io)
    raptor_free_iostream(io);
  if(statement)
    raptor_free_statement(statement);
  return failed;
}


/* A statement that the syntax cannot serialize, here one with a literal
 * for its subject, is missing from the document.  The end of that
 * document must fail and hand over no string, even though the statements
 * after it and the end itself had no trouble, since a caller may check
 * only the end.  The next document starts without the failure. */
static int
test_statement(raptor_world* world)
{
  char sentinel = 0;
  void* output = &sentinel;
  size_t length = 99;
  raptor_statement* statement;
  raptor_statement* rejected;
  raptor_serializer* ser;
  int failed = 1;

  if(!raptor_world_is_serializer_name(world, "turtle"))
    return 0;
  statement = new_test_statement(world);
  rejected = raptor_new_statement_from_nodes(world,
    raptor_new_term_from_literal(world, (const unsigned char*)"subject", NULL, NULL),
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/p"),
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/o"),
    NULL);
  ser = raptor_new_serializer(world, "turtle");
  logs = injected = 0;
  if(statement && rejected && ser) {
    failed = raptor_serializer_start_to_string(ser, NULL, &output, &length) ||
             raptor_serializer_serialize_statement(ser, statement) ||
             !raptor_serializer_serialize_statement(ser, rejected) ||
             logs != 1 ||
             raptor_serializer_serialize_statement(ser, statement) ||
             !raptor_serializer_serialize_end(ser) ||
             output || length || logs != 1;
    if(!failed) {
      failed = raptor_serializer_start_to_string(ser, NULL, &output, &length) ||
               raptor_serializer_serialize_statement(ser, statement) ||
               raptor_serializer_serialize_end(ser) ||
               !output || !length || logs != 1;
    }
  }
  if(ser)
    raptor_free_serializer(ser);
  if(output && output != &sentinel)
    raptor_free_memory(output);
  if(rejected)
    raptor_free_statement(rejected);
  if(statement)
    raptor_free_statement(statement);
  return failed;
}


/* The JSON serializers write URIs relative to the base, and the writer
 * they share has to format each one first.  When that fails, the key or
 * value is missing from the document, so its end must fail and hand over
 * no string: the callers of the writer do not look at its result, and a
 * document with a subject or a predicate missing ended as if complete.
 * So fail each allocation of a document whose URIs take the longest way
 * through the formatting.  A pass that ends well must have written the
 * document of the pass with no failure. */
static int
sweep_json(raptor_world* world, const char* name)
{
  enum { limit = 2000 };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/a/b/c");
  raptor_statement* statement = raptor_new_statement_from_nodes(world,
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/a/x/s"),
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/a/y/p"),
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/a/z/o"),
    NULL);
  char* expected = NULL;
  int lost = 0;
  int index;
  int failed = !base || !statement;

  /* Index 0 has no failure, and is the document to compare with */
  for(index = 0; !failed && index <= limit; index++) {
    raptor_serializer* ser = raptor_new_serializer(world, name);
    char sentinel = 0;
    void* output = &sentinel;
    size_t length = 99;
    int rc;

    if(!ser) {
      failed = 1;
      break;
    }
    logs = injected = 0;
    remaining = index;
    rc = raptor_serializer_start_to_string(ser, base, &output, &length);
    if(!rc) {
      raptor_serializer_serialize_statement(ser, statement);
      rc = raptor_serializer_serialize_end(ser);
    }
    remaining = 0;
    raptor_free_serializer(ser);
    if(output == &sentinel)
      output = NULL;
    if(!index && !rc && output) {
      expected = (char*)output;
      output = NULL;
    } else if(rc ? (output || !injected)
                 : (!output || !expected || strcmp((char*)output, expected))) {
      fprintf(stderr, "%s allocation %d failed (rc %d, injected %d, "
              "string %d)\n", name, index, rc, injected, output != NULL);
      failed = 1;
    }
    if(rc)
      lost++;
    if(output)
      raptor_free_memory(output);
    if(index && !injected)
      break;
  }
  if(!failed && (!expected || !lost || index > limit)) {
    fprintf(stderr, "%s sweep did not end, or no pass lost its document\n",
            name);
    failed = 1;
  }
  if(expected)
    raptor_free_memory(expected);
  if(statement)
    raptor_free_statement(statement);
  if(base)
    raptor_free_uri(base);
  return failed;
}

/* The JSON serializer that groups statements by subject keeps one of
 * two equal statements.  The second is not lost, so it must not fail,
 * nor fail the end of a document that has every statement it was given:
 * the non-zero result that it used to give now fails the document. */
static int
test_json_duplicate(raptor_world* world)
{
  raptor_statement* statement;
  void* documents[2] = { NULL, NULL };
  int count;
  int failed;

  if(!raptor_world_is_serializer_name(world, "json"))
    return 0;
  statement = new_test_statement(world);
  failed = !statement;
  /* A document of the statement once, then one of it twice */
  for(count = 1; !failed && count <= 2; count++) {
    raptor_serializer* ser = raptor_new_serializer(world, "json");
    size_t length = 0;
    int n;

    if(!ser) {
      failed = 1;
      break;
    }
    logs = 0;
    failed = raptor_serializer_start_to_string(ser, NULL,
                                               &documents[count - 1], &length);
    for(n = 0; !failed && n < count; n++)
      failed = raptor_serializer_serialize_statement(ser, statement);
    if(!failed)
      failed = raptor_serializer_serialize_end(ser) || logs ||
               !documents[count - 1];
    raptor_free_serializer(ser);
  }
  if(!failed)
    failed = strcmp((char*)documents[0], (char*)documents[1]);
  if(failed)
    fprintf(stderr, "JSON duplicate statement failed (documents %d %d)\n",
            documents[0] != NULL, documents[1] != NULL);
  for(count = 0; count < 2; count++)
    if(documents[count])
      raptor_free_memory(documents[count]);
  if(statement)
    raptor_free_statement(statement);
  return failed;
}

static int
test_json_relative(raptor_world* world)
{
  int failed = 0;

  if(raptor_world_is_serializer_name(world, "json"))
    failed = sweep_json(world, "json");
  if(!failed && raptor_world_is_serializer_name(world, "json-triples"))
    failed = sweep_json(world, "json-triples");
  return failed;
}


const fault_test tests_serializer[] = {
  { "start", test_start },
  { "abandon", test_abandon },
  { "own-stream", test_own_stream },
  { "statement", test_statement },
  { "json-relative", test_json_relative },
  { "json-duplicate", test_json_duplicate },
  { "start-header", test_start_header },
  { "block-stream", test_block_stream },
  TEST_END
};
