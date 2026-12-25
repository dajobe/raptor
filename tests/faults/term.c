/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * term.c - Fault injection tests of the term constructors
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


/* Make a term with each allocation failing in turn.  There must be no
 * term and no error, since nothing is wrong with the string.  A NULL
 * @string makes a blank node with a generated identifier. */
static int
sweep_term(raptor_world* world, const char* string)
{
  int index;

  for(index = 1; ; index++) {
    raptor_term* term;
    int made;

    logs = injected = 0;
    remaining = index;
    if(string)
      term = raptor_new_term_from_counted_string(world,
                                                 (const unsigned char*)string,
                                                 0);
    else
      term = raptor_new_term_from_blank(world, NULL);
    remaining = 0;
    made = term != NULL;
    if(term)
      raptor_free_term(term);
    if(made == injected || logs) {
      fprintf(stderr, "Term %s allocation %d made %d logs %d\n",
              string ? string : "(generated)", index, made, logs);
      return 1;
    }
    if(!injected)
      break;
  }
  /* A sweep that failed nothing has tested nothing */
  return index == 1;
}

/* raptor_new_term_from_counted_string() shares the term parser of the
 * N-Triples parser, which must not take a failed allocation for an error
 * in the string */
static int
test_string(raptor_world* world)
{
  static const char* const strings[] = {
    "<http://example.org/term>",
    "_:label",
    "\"plain\"",
    "\"tagged\"@en-GB",
    "\"typed\"^^<http://example.org/term-datatype>",
    "123"
  };
  size_t i;

  for(i = 0; i < sizeof(strings) / sizeof(strings[0]); i++) {
    if(sweep_term(world, strings[i]))
      return 1;
  }
  return 0;
}

/* A string that is not a term still is reported as one error */
static int
test_bad_string(raptor_world* world)
{
  static const char* const strings[] = {
    "<relative>",
    "\"bad\\q\"",
    "\"typed\"^^<relative>"
  };
  size_t i;

  for(i = 0; i < sizeof(strings) / sizeof(strings[0]); i++) {
    raptor_term* term;

    logs = 0;
    term = raptor_new_term_from_counted_string(world,
                                               (const unsigned char*)strings[i],
                                               0);
    if(term)
      raptor_free_term(term);
    if(term || logs != 1) {
      fprintf(stderr, "Bad term %s made %d logs %d\n", strings[i],
              term != NULL, logs);
      return 1;
    }
  }
  return 0;
}

static int
test_generated_blank(raptor_world* world)
{
  return sweep_term(world, NULL);
}


const fault_test tests_term[] = {
  { "string", test_string },
  { "bad-string", test_bad_string },
  { "generated-blank", test_generated_blank },
  TEST_END
};
