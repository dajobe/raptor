/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * ntriples.c - Fault injection tests of the N-Triples and N-Quads parsers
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
 * The parsers skipped the line of a term that they had no memory for and
 * returned success: https://github.com/dajobe/raptor/issues/173
 */

#include "faults.h"

/* These tests need the N-Triples or the N-Quads parser, which share their
 * code, and each parser has tests of its own.  A build with neither has
 * the empty table at the end of this file. */
#if defined(RAPTOR_PARSER_NTRIPLES) || defined(RAPTOR_PARSER_NQUADS)


#define S "<http://example.org/s"
#define P "> <http://example.org/p"

/* Every kind of term.  The URIs and labels differ so that each one is
 * allocated and not found among those of an earlier line. */
#define TRIPLES \
  S "1" P "1> <http://example.org/o1> .\n" \
  "# comment\n" \
  "_:b1 <http://example.org/p2> _:b2 .\n" \
  S "3" P "3> \"plain\" .\r\n" \
  S "4" P "4> \"tagged\"@en-GB .\n" \
  S "5" P "5> \"typed\"^^<http://example.org/dt> .\n"

#ifdef RAPTOR_PARSER_NTRIPLES
static const unsigned char ntriples_doc[] = TRIPLES;
#endif

#ifdef RAPTOR_PARSER_NQUADS
/* A graph name that is lost must fail the parse too, and not put the
 * statement into the default graph */
static const unsigned char nquads_doc[] = TRIPLES
  S "6" P "6> \"in graph\" <http://example.org/g> .\n"
  "_:b3 <http://example.org/p7> \"in blank graph\" _:g .\n";
#endif

/* The statements and graph marks of a parse */
struct line_counts {
  int statements;
  int starts;
  int ends;
};

static void
count_line_statement(void* data, raptor_statement* statement)
{
  ((struct line_counts*)data)->statements++;
}

static void
count_line_marks(void* data, raptor_uri* graph, int flags)
{
  struct line_counts* counts = (struct line_counts*)data;
  if(flags & RAPTOR_GRAPH_MARK_START)
    counts->starts++;
  else
    counts->ends++;
}


/* Fail each allocation of a document that is sent as one final chunk,
 * then use the parser again.  The chunk that fails is the last of its
 * document, so it must end the graph if it started one, and what it left
 * unread must not turn up in the next document. */
static int
sweep_reuse(raptor_world* world, const char* name, const unsigned char* doc,
            int statements)
{
  static const unsigned char next[] = "<urn:s> <urn:p> <urn:o> .\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = !base;
  int index;

  for(index = 1; !failed; index++) {
    struct line_counts counts = { 0, 0, 0 };
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc = 0;
    int was_injected;

    if(!parser) {
      failed = 1;
      break;
    }
    raptor_parser_set_statement_handler(parser, &counts, count_line_statement);
    raptor_parser_set_graph_mark_handler(parser, &counts, count_line_marks);
    logs = injected = 0;
    failed = raptor_parser_parse_start(parser, base);
    if(!failed) {
      remaining = index;
      rc = raptor_parser_parse_chunk(parser, doc, strlen((const char*)doc), 1);
      remaining = 0;
      failed = !!rc != injected || logs || counts.starts != counts.ends ||
               counts.starts != !!counts.statements ||
               (injected ? counts.statements >= statements :
                           counts.statements != statements);
    }
    was_injected = injected;
    if(failed)
      fprintf(stderr, "%s chunk allocation %d rc %d logs %d "
              "statements %d starts %d ends %d\n", name, index, rc, logs,
              counts.statements, counts.starts, counts.ends);
    else {
      counts.statements = counts.starts = counts.ends = 0;
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, next, sizeof(next) - 1, 1) ||
               logs || counts.statements != 1 || counts.starts != 1 ||
               counts.ends != 1;
      if(failed)
        fprintf(stderr, "%s reuse after allocation %d logs %d statements %d "
                "starts %d ends %d\n", name, index, logs, counts.statements,
                counts.starts, counts.ends);
    }
    raptor_free_parser(parser);
    if(!was_injected)
      break;
  }
  if(base)
    raptor_free_uri(base);
  /* A sweep that failed nothing has tested nothing */
  return failed || index == 1;
}


/* A line with a syntax error is reported and skipped, and does not hide
 * an allocation that fails in the lines around it or in the same line.
 *
 * One allocation can be for the message of the error, if the C library
 * has no vasprintf() of its own.  The message then goes to the standard
 * error stream and nothing is lost of the input, so that pass is the one
 * that may succeed after a failure. */
static int
sweep_syntax(raptor_world* world, const char* name)
{
  static const unsigned char doc[] =
    S "1" P "1> \"first\" .\n"
    S "2" P "2> \"bad\\q\" .\n"
    S "3" P "3> \"last\" .\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int messages = 0;
  int failed = !base;
  int index;

  for(index = 1; !failed; index++) {
    int count = 0;
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc = 1;

    if(!parser) {
      failed = 1;
      break;
    }
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    logs = injected = late_logs = located = 0;
    if(!raptor_parser_parse_start(parser, base)) {
      remaining = index;
      rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
      remaining = 0;
    }
    raptor_free_parser(parser);
    if(!injected)
      failed = rc || logs != 1 || !located || count != 2;
    else if(rc)
      failed = late_logs || count > 1;
    else
      failed = ++messages > 1 || logs || count != 2;
    if(failed)
      fprintf(stderr, "%s syntax allocation %d rc %d logs %d statements %d\n",
              name, index, rc, logs, count);
    if(!injected)
      break;
  }
  if(base)
    raptor_free_uri(base);
  return failed || index == 1;
}


#ifdef RAPTOR_PARSER_NTRIPLES
static int
check_ntriples(void* data, int count)
{
  return count != 5;
}

static int
test_ntriples_sweep(raptor_world* world)
{
  static const parser_sweep extra = { -1, NULL, NULL, 0, check_ntriples };
  return sweep_parser(world, "ntriples", ntriples_doc, &extra);
}

static int
test_ntriples_reuse(raptor_world* world)
{
  return sweep_reuse(world, "ntriples", ntriples_doc, 5);
}

static int
test_ntriples_syntax(raptor_world* world)
{
  return sweep_syntax(world, "ntriples");
}
#endif


#ifdef RAPTOR_PARSER_NQUADS
static int
check_nquads(void* data, int count)
{
  return count != 7;
}

static int
test_nquads_sweep(raptor_world* world)
{
  static const parser_sweep extra = { -1, NULL, NULL, 0, check_nquads };
  return sweep_parser(world, "nquads", nquads_doc, &extra);
}

static int
test_nquads_reuse(raptor_world* world)
{
  return sweep_reuse(world, "nquads", nquads_doc, 7);
}

static int
test_nquads_syntax(raptor_world* world)
{
  return sweep_syntax(world, "nquads");
}
#endif


const fault_test tests_ntriples[] = {
#ifdef RAPTOR_PARSER_NTRIPLES
  { "ntriples-sweep", test_ntriples_sweep },
  { "ntriples-reuse", test_ntriples_reuse },
  { "ntriples-syntax", test_ntriples_syntax },
#endif
#ifdef RAPTOR_PARSER_NQUADS
  { "nquads-sweep", test_nquads_sweep },
  { "nquads-reuse", test_nquads_reuse },
  { "nquads-syntax", test_nquads_syntax },
#endif
  TEST_END
};

#else

/* A build without the two parsers has none of these tests */
const fault_test tests_ntriples[] = { TEST_END };

#endif
