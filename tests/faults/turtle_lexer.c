/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * turtle_lexer.c - Fault injection tests of the Turtle scanner's memory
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

/* These tests need the scanner, which the library has for the Turtle
 * and the TriG parsers.  A build without both has the empty table at
 * the end of this file. */
#if defined(RAPTOR_PARSER_TURTLE) || defined(RAPTOR_PARSER_TRIG)

/* Internal entry points of the statically linked library */
void* turtle_lexer_alloc(size_t, void*);
void* turtle_lexer_realloc(void*, size_t, void*);
void turtle_lexer_free(void*, void*);
int turtle_lexer_lex_init_extra(void*, void**);
int turtle_lexer_lex_destroy(void*);


/* Flex stores pointers and structures in memory from the lexer
 * allocator, which puts its own header in front of the scanner and,
 * with LEXER_ALLOC_TRACKING, in front of each block. */
static int
test_alignment(raptor_world* world)
{
  struct probe { char c; union { void* p; size_t size; long double ld; } u; };
  const size_t align = offsetof(struct probe, u);
  void* scanner = turtle_lexer_alloc(64, NULL);
  void* block;
  void* grown;
  int failed = 1;

  if(!scanner)
    return 1;
  block = turtle_lexer_alloc(24, scanner);
  if(block && !((size_t)scanner % align) && !((size_t)block % align)) {
    memset(block, 0x5a, 24);
    /* The scanner keeps its pointer when the allocator reports failure. */
    injected = 0;
    armed.resize = 1;
    grown = turtle_lexer_realloc(block, 1024 * 1024, scanner);
    armed.resize = 0;
    if(grown)
      /* The resize was not failed, and the block may have moved */
      block = grown;
    else if(injected && ((unsigned char*)block)[23] == 0x5a) {
      grown = turtle_lexer_realloc(block, 1024 * 1024, scanner);
      if(grown) {
        block = grown;
        failed = ((size_t)block % align) || ((unsigned char*)block)[23] != 0x5a;
      }
    }
  }
  /* This test bypasses the generated scanner destructor. */
  if(block)
    turtle_lexer_free(block, scanner);
  turtle_lexer_free(scanner, scanner);
  return failed;
}


/* Flex's own init_extra would allocate a scanner without the state
 * header, which the destructor then frees from the wrong address. */
static int
test_init_extra(raptor_world* world)
{
  void* scanner = NULL;

  if(turtle_lexer_lex_init_extra(NULL, &scanner) || !scanner)
    return 1;
  turtle_lexer_lex_destroy(scanner);
  return 0;
}


const fault_test tests_turtle_lexer[] = {
  { "alignment", test_alignment },
  { "init-extra", test_init_extra },
  TEST_END
};

#else

/* A build without the Turtle and the TriG parsers has none of these tests */
const fault_test tests_turtle_lexer[] = { TEST_END };

#endif
