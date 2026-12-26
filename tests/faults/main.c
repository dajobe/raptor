/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * main.c - Raptor fault injection tests
 * Allocation and output failures must be reported to the caller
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

/*
 * These tests began as the regression tests for
 * https://github.com/dajobe/raptor/issues/142
 *
 * This file holds the runner.  The tests of each part of the library are
 * in a file of their own, <part>.c, which exports a table of them.  What
 * the tests share is declared in faults.h and is in these files:
 *
 *   inject.c             the wrapped functions and the faults they arm
 *   support.c            log and stream handlers, and the shared input
 *   parser_sweeps.c      checks that any parser can be given
 *   serializer_sweeps.c  checks that any serializer can be given
 *
 * To add a test, write a function that takes the world and returns
 * non-zero on failure, and add it to the table at the end of its file.
 * To add a file, also declare its table in faults.h, list it in suites[]
 * below and add the file to Makefile.am and CMakeLists.txt.  If its tests
 * need a parser or a serializer that a build can be without, give it the
 * condition and the empty table that rdfxml.c has.
 *
 * Run from a configured build tree with libxml2.  The linker must support
 * GNU ld's --wrap option.  Builds with memory signing are not covered: the
 * Autotools build leaves the test out of them.
 *
 * A build has the tests of the formats that it has.  The program names
 * each suite that it leaves out, and what a suite needs is at the top of
 * its file.  A test that needs one more format than the rest of its suite
 * asks the world for it and passes without it.
 *
 *   make -C tests/faults raptor_faults_test
 *   tests/faults/raptor_faults_test [SUITE [TEST]]
 *   valgrind --leak-check=full --error-exitcode=1 \
 *     tests/faults/raptor_faults_test
 *
 * For CMake, build and run the test from the build directory.
 *
 *   cmake --build . --target raptor_faults_test
 *   ctest -R '^faults$' --output-on-failure
 *
 * Run the Turtle sweeps under Valgrind or LeakSanitizer to check that
 * destroying a scanner releases its buffers after an allocation fails.
 *
 * How to read a sweep
 *
 * Each pass repeats an operation with a fresh parser, serializer or world.
 * Pass N fails the Nth wrapped allocation in the part under test.  The
 * first pass that reaches the end without injecting a failure is the
 * success case.  Allocation numbers are local to the operation and build.
 * To trace a reported number, run the one test by naming its suite and
 * test on the command line and stop in it at that index.  Then break in
 * fail_allocation() in inject.c when remaining is 1 and inspect the call
 * stack to find the allocation that failed.
 *
 * For required allocations, callers must observe failure through the API
 * without receiving an error about their input.  Tests of malformed input
 * also check that real diagnostics still reach the log handler.  Valgrind
 * checks what the return codes cannot tell us about partially built objects
 * and their cleanup.
 */

#include "faults.h"


/* The tests in the order that the library was fixed.  Freeing a world
 * cleans up libxml2's global state, so tests that make worlds of their own
 * cannot run while the shared one is open: they are given none. */
static const struct {
  const char* name;
  const fault_test* tests;
  int own_world;
} suites[] = {
  { "world", tests_world, 1 },
  { "iostream", tests_iostream, 0 },
  { "serializer", tests_serializer, 0 },
  { "rdfxml-serializer", tests_rdfxml_serializer, 0 },
  { "sax2", tests_sax2, 0 },
  { "rdfxml", tests_rdfxml, 0 },
  { "rss", tests_rss, 0 },
  { "rss-serializer", tests_rss_serializer, 0 },
  { "turtle", tests_turtle, 0 },
  { "turtle-lexer", tests_turtle_lexer, 0 },
  { "turtle-serializer", tests_turtle_serializer, 0 },
  { "ntriples", tests_ntriples, 0 },
  { "json", tests_json, 0 },
  { "term", tests_term, 0 },
  { "www", tests_www, 0 },
  { "rdfa", tests_rdfa, 0 },
  { "grddl", tests_grddl, 0 },
  { NULL, NULL, 0 }
};


int
main(int argc, char* argv[])
{
  const char* program = strrchr(argv[0], '/');
  const char* suite_name = argc > 1 ? argv[1] : NULL;
  const char* test_name = argc > 2 ? argv[2] : NULL;
  raptor_world* world = NULL;
  int total = 0;
  int failures = 0;
  int left_out = 0;
  int i;

  program = program ? program + 1 : argv[0];
  if(argc > 3) {
    fprintf(stderr, "USAGE: %s [SUITE [TEST]]\n", program);
    return 1;
  }

  /* The result that Automake and CTest take for a test that was not
   * run */
  if(wrappers_reach_libxml()) {
    fprintf(stderr, "%s: libxml2 is linked statically, where failing the "
            "allocations of the library fails its own too: skipped\n",
            program);
    return 77;
  }

  for(i = 0; suites[i].name; i++) {
    const fault_test* test;

    if(suite_name && strcmp(suite_name, suites[i].name))
      continue;
    if(!suites[i].tests->name) {
      fprintf(stderr, "%s: The %s tests are left out of this build\n",
              program, suites[i].name);
      left_out++;
      continue;
    }
    for(test = suites[i].tests; test->name; test++) {
      int failed;

      if(test_name && strcmp(test_name, test->name))
        continue;
      if(world && suites[i].own_world) {
        raptor_free_world(world);
        world = NULL;
      }
      if(!world && !suites[i].own_world) {
        world = raptor_new_world();
        if(!world || raptor_world_open(world)) {
          fprintf(stderr, "%s: Failed to open a world\n", program);
          if(world)
            raptor_free_world(world);
          return 1;
        }
        raptor_world_set_log_handler(world, NULL, count_logs);
      }
      total++;
      reset_faults();
      failed = test->run(world);
      reset_faults();
      if(failed) {
        fprintf(stderr, "%s: %s %s FAILED\n", program, suites[i].name, test->name);
        failures++;
      }
    }
  }
  if(world)
    raptor_free_world(world);

  /* As for a test that was not run */
  if(suite_name && !total && left_out)
    return 77;
  if(suite_name && !total) {
    fprintf(stderr, "%s: No test is named %s%s%s\n", program, suite_name,
            test_name ? " " : "", test_name ? test_name : "");
    return 1;
  }
  printf("%s: %d regression test%s, %d failed\n", program, total,
         total == 1 ? "" : "s", failures);
  return failures != 0;
}
