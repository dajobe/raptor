/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue142_turtle.c - Issue 142 tests of the Turtle parser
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


/* The prefixes of one document are not declared in the next.  A parser
 * that is started again must reject a name that only the document
 * before it declared, and deliver nothing for it. */
static int
test_reuse(raptor_world* world)
{
  const unsigned char first[] =
    "@prefix ex: <http://example.org/ns#> .\nex:s ex:p 1 .";
  const unsigned char second[] = "ex:s ex:p 2 .";
  int count = 0;
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    injected = logs = 0;
    failed = raptor_parser_parse_chunk(parser, first, sizeof(first) - 1, 1) ||
             count != 1 || logs;
    if(!failed) {
      count = 0;
      failed = raptor_parser_parse_start(parser, base);
      if(!failed) {
        raptor_parser_parse_chunk(parser, second, sizeof(second) - 1, 1);
        failed = !logs || count;
      }
    }
  }
  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  return failed;
}


const issue142_test tests_turtle[] = {
  { "reuse", test_reuse },
  TEST_END
};
