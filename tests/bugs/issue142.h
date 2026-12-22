/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue142.h - Shared declarations of the tests for GitHub issue 142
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

#ifndef ISSUE142_H
#define ISSUE142_H

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#include <raptor2.h>

/* A test returns non-zero when it fails.  It is given a world that is
 * open and whose log handler is count_logs(), or NULL if its suite is
 * listed in issue142.c as making worlds of its own. */
typedef struct {
  const char* name;
  int (*run)(raptor_world* world);
} issue142_test;

#define TEST_END { NULL, NULL }


/* Fault injection, in issue142.c.  The wrapped functions have no test
 * context argument, so the state is global: run one case at a time, reset
 * its observations and disarm injection before unrelated cleanup. */
extern int remaining;        /* Countdown to the next failure, zero disables it */
extern int injected;         /* The requested fault actually occurred */
extern int logs;             /* Error and fatal messages seen by count_logs() */
extern int located;          /* Messages that had a URI and line number 2 */

/* One-shot faults select a particular call when counting all allocations
 * would also include unrelated work.  Each wrapper clears its own trigger. */
extern size_t token_size;    /* malloc() of exactly this size */
extern raptor_parser* abort_parser; /* Abort this at that malloc(), which
                                     * then succeeds, in place of failing */
extern int fail_resize;      /* realloc() */
extern int fail_namespaces;  /* raptor_new_namespaces() */
extern int fail_format;      /* raptor_namespace_format_as_xml() */
extern int fail_context;     /* xmlCreatePushParserCtxt() */
extern int fail_text;        /* xmlNewText() */
extern int fail_chunk;       /* xmlParseChunk(), which then returns what
                              * libxml does when it has no memory */
extern int fail_entity;      /* xmlParseCtxtExternalEntity(), likewise.
                              * With 2 the call is made, and the first
                              * node that libxml allocates in it fails:
                              * see hook_xml_allocator() */
extern int fail_prefs;       /* xsltNewSecurityPrefs(), in a GRDDL build */

/* The allocations that libxml makes for itself go through pointers that
 * it keeps, where the linker cannot redirect them.  hook_xml_allocator()
 * points them at functions of the harness, or back at what they were.
 * Those functions pass every call on to the allocator that libxml had.
 * While they are hooked, the next allocation of at least fail_xml_least
 * bytes fails, or the next of exactly fail_xml_exact bytes.  Choosing by
 * size picks an allocation that every libxml makes and that it survives
 * the failure of; counting them would depend on the version. */
extern size_t fail_xml_least;
extern size_t fail_xml_exact;
int hook_xml_allocator(int on);

/* Countdown to a failed write by the stream handlers below */
extern int writes_remaining;

/* How often the GRDDL parser set up and tore down libxslt, which it
 * does for the whole process.  Both stay 0 in a build without GRDDL. */
extern int grddl_setups;
extern int grddl_teardowns;

void count_logs(void* data, raptor_log_message* message);

/* The start of the text of the last error that count_logs() saw, and
 * how many errors it saw after an allocation had been failed */
extern char log_text[160];
extern int late_logs;
int check_late_logs(const char* expected);
void count_statement(void* data, raptor_statement* statement);
int fail_write_bytes(void* data, const void* ptr, size_t size, size_t nmemb);
int fail_write_byte(void* data, const int byte);


/* Shared input */
extern const unsigned char turtle_doc[];

raptor_statement* new_test_statement(raptor_world* world);
int add_graph(raptor_world* world, raptor_serializer* ser, raptor_uri* base,
              const unsigned char* doc);


/* What a caller of sweep_parser() wants beyond the return codes.  The
 * handler also sees every statement.  @data is cleared before each pass.
 * @check judges the pass with no failure, given the number of statements
 * it delivered, and returns non-zero if that pass was wrong. */
typedef struct {
  int option;                         /* A raptor_option to turn on, or -1 */
  raptor_statement_handler handler;
  void* data;
  size_t size;
  int (*check)(void* data, int count);
} parser_sweep;

/* Serializer operations that sweep_operation() can fail.  Keep the cases
 * grouped by format: the ranges select a writer and what to preload. */
enum operation {
  RDFXML_STATEMENT, RDFXML_END, ABBREV_END, TURTLE_STATEMENT, TURTLE_FLUSH,
  TURTLE_END, TURTLE_COLLECTION
};

/* Checks shared by the tests of more than one format, in issue142.c */
int sweep_parser(raptor_world* world, const char* name,
                 const unsigned char* doc, const parser_sweep* extra);
int check_writer_parser(raptor_world* world, const char* name,
                        const unsigned char* doc);
int check_truncated_parse(raptor_world* world, const char* name,
                          const unsigned char* doc);
int sweep_serializer(raptor_world* world, const char* name, const char* triples);
int check_embedded_digest(raptor_world* world);
int sweep_operation(raptor_world* world, enum operation op);
int check_namespaces(raptor_world* world, const char* name);
int check_serializer_reuse(raptor_world* world, const char* name,
                           const unsigned char* first,
                           const unsigned char* second);


/* The tests of each part of the library, one file each */
extern const issue142_test tests_world[];
extern const issue142_test tests_iostream[];
extern const issue142_test tests_serializer[];
extern const issue142_test tests_rdfxml_serializer[];
extern const issue142_test tests_sax2[];
extern const issue142_test tests_rdfxml[];
extern const issue142_test tests_rss[];
extern const issue142_test tests_rss_serializer[];
extern const issue142_test tests_turtle[];
extern const issue142_test tests_turtle_lexer[];
extern const issue142_test tests_turtle_serializer[];

#endif
