/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue142_iostream.c - Issue 142 tests of streams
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

#include "issue142.h"

/* Internal entry point of the statically linked library */
int raptor_iostream_failed(raptor_iostream*);


/* A failed append must stay visible at finalization and must never
 * publish a partial string, even if the caller ignores the write result. */
static int
test_string_output(raptor_world* world)
{
  int index;
  for(index = 1; ; index++) {
    void* output = NULL;
    size_t length = 0;
    raptor_iostream* io = raptor_new_iostream_to_string(world, &output, &length, NULL);
    int rc;
    if(!io)
      return 1;
    logs = injected = 0;
    remaining = index;
    raptor_iostream_write_byte('a', io);
    raptor_iostream_write_bytes("bc", 1, 2, io);
    rc = raptor_iostream_write_end(io);
    remaining = 0;
    raptor_free_iostream(io);
    if(logs || !!rc != injected ||
       (injected ? (output != NULL || length != 0) :
                   (!output || length != 3 || memcmp(output, "abc", 3)))) {
      if(output)
        raptor_free_memory(output);
      return 1;
    }
    if(output)
      raptor_free_memory(output);
    if(!injected)
      return 0;
  }
}


/* Output that is lost before it reaches the handler, here the digits of
 * a number whose scratch buffer could not be allocated, leaves the
 * handler holding the text before it.  Neither ending the stream nor,
 * in mode 1, destroying it without an end may store that text. */
static int
test_string_lost(raptor_world* world)
{
  int mode;
  for(mode = 0; mode < 2; mode++) {
    int index;
    for(index = 1; ; index++) {
      void* output = NULL;
      size_t length = 0;
      raptor_iostream* io = raptor_new_iostream_to_string(world, &output, &length, NULL);
      int rc = 0;
      int failed;
      if(!io)
        return 1;
      raptor_iostream_write_bytes("ab", 1, 2, io);
      logs = injected = 0;
      remaining = index;
      raptor_iostream_hexadecimal_write(255, 4, io);
      if(mode == 0)
        rc = raptor_iostream_write_end(io);
      remaining = 0;
      raptor_free_iostream(io);
      failed = logs || (mode == 0 && !!rc != injected) ||
               (!injected && index == 1) ||
               (injected ? (output != NULL || length != 0) :
                           (!output || length != 6 || memcmp(output, "ab00FF", 6)));
      if(output)
        raptor_free_memory(output);
      if(failed) {
        fprintf(stderr, "Lost string output mode %d allocation %d failed\n",
                mode, index);
        return 1;
      }
      if(!injected)
        break;
    }
  }
  return 0;
}


/* Writing a string buffer joins its parts first, which allocates.  If
 * that fails there is no text to give the handler: the write must fail
 * and the stream must remember it, without calling the handler. */
static int
test_stringbuffer(raptor_world* world)
{
  int index;
  for(index = 1; ; index++) {
    void* output = NULL;
    size_t length = 0;
    raptor_stringbuffer* sb = raptor_new_stringbuffer();
    raptor_iostream* io = raptor_new_iostream_to_string(world, &output, &length, NULL);
    int failed = 1;

    if(sb && io &&
       !raptor_stringbuffer_append_counted_string(sb, (const unsigned char*)"ab", 2, 1) &&
       !raptor_stringbuffer_append_counted_string(sb, (const unsigned char*)"cd", 2, 1)) {
      int write_rc;
      int write_injected;
      int write_failed;
      int rc;
      logs = injected = 0;
      remaining = index;
      write_rc = raptor_stringbuffer_write(sb, io);
      write_injected = injected;
      write_failed = raptor_iostream_failed(io);
      rc = raptor_iostream_write_end(io);
      remaining = 0;
      failed = logs || !!rc != injected || (!injected && index == 1) ||
               !!write_rc != write_injected || write_failed != write_injected ||
               (injected ? (output != NULL || length != 0) :
                           (!output || length != 4 || memcmp(output, "abcd", 4)));
    }
    if(io)
      raptor_free_iostream(io);
    if(sb)
      raptor_free_stringbuffer(sb);
    if(output)
      raptor_free_memory(output);
    if(failed) {
      fprintf(stderr, "String buffer write allocation %d failed\n", index);
      return 1;
    }
    if(!injected)
      return 0;
  }
}


/* Accept one object of each block that is offered */
static int
short_write_bytes(void* data, const void* ptr, size_t size, size_t nmemb)
{
  (*(int*)data)++;
  return nmemb ? 1 : 0;
}

/* A short count from raptor_iostream_write_bytes() is for its caller to
 * act on, here by writing the rest, and leaves the stream usable.  The
 * writers that promise a whole string have no such caller, so there the
 * rest is lost output that the stream must remember. */
static int
test_short_write(raptor_world* world)
{
  static const raptor_iostream_handler handler = {
    2, NULL, NULL, NULL, short_write_bytes, NULL, NULL, NULL
  };
  int calls = 0;
  raptor_iostream* io = raptor_new_iostream_from_handler(world, &calls, &handler);
  int failed;

  if(!io)
    return 1;
  failed = raptor_iostream_write_bytes("abc", 1, 3, io) != 1 ||
           raptor_iostream_write_bytes("bc", 1, 2, io) != 1 ||
           raptor_iostream_write_bytes("c", 1, 1, io) != 1 ||
           calls != 3 || raptor_iostream_failed(io) ||
           !raptor_iostream_counted_string_write("abc", 3, io) ||
           !raptor_iostream_failed(io) ||
           raptor_iostream_write_bytes("c", 1, 1, io) >= 0 || calls != 4;
  raptor_free_iostream(io);
  return failed;
}


/* Count the calls and accept every object */
static int
count_write_bytes(void* data, const void* ptr, size_t size, size_t nmemb)
{
  (*(int*)data)++;
  return (int)nmemb;
}

/* Count the calls and accept every byte */
static int
count_write_byte(void* data, const int byte)
{
  (*(int*)data)++;
  return 0;
}

/* A block write returns the number of objects written, as fwrite()
 * does, whichever kind of stream takes them: three for three objects of
 * two bytes each, and none when there are no objects or they have no
 * size.  Such a request writes nothing and is not offered to a handler,
 * so a stream that takes single bytes only does not fail over it. */
static int
test_block_count(raptor_world* world)
{
  static const raptor_iostream_handler handler = {
    2, NULL, NULL, NULL, count_write_bytes, NULL, NULL, NULL
  };
  int kind;
  for(kind = 0; kind < 3; kind++) {
    void* output = NULL;
    size_t length = 0;
    int calls = 0;
    raptor_iostream* io;
    int failed;

    if(kind == 0)
      io = raptor_new_iostream_to_string(world, &output, &length, NULL);
    else if(kind == 1)
      io = raptor_new_iostream_to_sink(world);
    else
      io = raptor_new_iostream_from_handler(world, &calls, &handler);
    if(!io)
      return 1;
    failed = raptor_iostream_write_bytes("abcdef", 2, 3, io) != 3 ||
             raptor_iostream_write_bytes("gh", 0, 3, io) != 0 ||
             raptor_iostream_write_bytes("gh", 2, 0, io) != 0 ||
             raptor_iostream_tell(io) != 6 || raptor_iostream_failed(io) ||
             (kind == 2 && calls != 1) ||
             raptor_iostream_write_end(io);
    raptor_free_iostream(io);
    if(kind == 0 && (!output || length != 6 || memcmp(output, "abcdef", 6)))
      failed = 1;
    if(output)
      raptor_free_memory(output);
    if(failed) {
      fprintf(stderr, "Block write count on stream kind %d failed\n", kind);
      return 1;
    }
  }
  if(1) {
    static const raptor_iostream_handler bytes_only = {
      2, NULL, NULL, count_write_byte, NULL, NULL, NULL, NULL
    };
    int calls = 0;
    raptor_iostream* io = raptor_new_iostream_from_handler(world, &calls, &bytes_only);
    int failed;

    if(!io)
      return 1;
    failed = raptor_iostream_write_bytes("gh", 0, 3, io) != 0 ||
             raptor_iostream_write_bytes("gh", 2, 0, io) != 0 ||
             raptor_iostream_failed(io) ||
             raptor_iostream_write_byte('a', io) || calls != 1 ||
             raptor_iostream_tell(io) != 1 ||
             /* while a block with something in it has nowhere to go */
             raptor_iostream_write_bytes("gh", 1, 2, io) >= 0 ||
             !raptor_iostream_failed(io) ||
             /* and a byte that the failed stream refuses is not counted */
             !raptor_iostream_write_byte('b', io) || calls != 1 ||
             raptor_iostream_tell(io) != 1;
    raptor_free_iostream(io);
    if(failed) {
      fprintf(stderr, "Block write count on a byte stream failed\n");
      return 1;
    }
  }
  return 0;
}


const issue142_test tests_iostream[] = {
  { "string-output", test_string_output },
  { "string-lost", test_string_lost },
  { "stringbuffer", test_stringbuffer },
  { "short-write", test_short_write },
  { "block-count", test_block_count },
  TEST_END
};
