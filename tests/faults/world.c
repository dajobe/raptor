/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * world.c - Fault injection tests of world initialization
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


/* Open a new world with one fault armed: allocation @index, or if that
 * is 0 the libxslt security preferences of the GRDDL parser.  Then retry
 * on the same world with injection disabled.  A world that opens after a
 * failed attempt must register what a world that never failed does:
 * comparing the factory counts catches a partially initialized world
 * that claims to be open.
 *
 * The GRDDL parser cleans up libxslt for the whole process when a world
 * lets go of its parsers.  An attempt that failed before it set libxslt
 * up must not do that, or opening a world could take libxslt away from
 * the rest of the application: each world tears down as often as it set
 * up.
 *
 * Returns whether the fault was reached, or -1 if the check failed. */
static int
open_with_fault(int index, int parsers, int serializers)
{
  raptor_world* world = raptor_new_world();
  int reached;
  int rc;

  if(!world)
    return -1;
  raptor_world_set_log_handler(world, NULL, count_logs);
  logs = injected = 0;
  grddl_setups = grddl_teardowns = 0;
  remaining = index;
  armed.prefs = !index;
  rc = raptor_world_open(world);
  remaining = 0;
  armed.prefs = 0;
  reached = injected;
  if((!!rc != reached) || raptor_world_open(world) || logs ||
     raptor_world_get_parsers_count(world) != parsers ||
     raptor_world_get_serializers_count(world) != serializers) {
    fprintf(stderr, "World initialization failed at allocation %d\n", index);
    raptor_free_world(world);
    return -1;
  }
  raptor_free_world(world);
  if(grddl_teardowns != grddl_setups) {
    fprintf(stderr, "World initialization that failed at allocation %d "
            "set libxslt up %d times and tore it down %d times\n",
            index, grddl_setups, grddl_teardowns);
    return -1;
  }
  return reached;
}

/* Fail each allocation of an open in turn, and then the one that the
 * sweep cannot reach.  Without the security preferences the GRDDL parser
 * would run XSLT with no restrictions, so that world must not open. */
static int
test_open(raptor_world* unused)
{
  raptor_world* world = raptor_new_world();
  int parsers;
  int serializers;
  int index;

  if(!world)
    return 1;
  if(raptor_world_open(world)) {
    raptor_free_world(world);
    return 1;
  }
  parsers = raptor_world_get_parsers_count(world);
  serializers = raptor_world_get_serializers_count(world);
  raptor_free_world(world);
  /* A build can leave out every parser or serializer */
  if(parsers < 0 || serializers < 0)
    return 1;

  for(index = 1; index <= 500; index++) {
    int reached = open_with_fault(index, parsers, serializers);
    if(reached < 0 || (!reached && index == 1))
      return 1;
    if(!reached)
      break;
  }
  if(index > 500) {
    fprintf(stderr, "World sweep never reached its success case\n");
    return 1;
  }
#ifdef RAPTOR_PARSER_GRDDL
  if(open_with_fault(0, parsers, serializers) != 1) {
    fprintf(stderr, "World opened without XSLT security preferences\n");
    return 1;
  }
#endif
  return 0;
}


const fault_test tests_world[] = {
  { "open", test_open },
  TEST_END
};
