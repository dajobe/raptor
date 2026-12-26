/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * faults.h - Shared declarations of the fault injection tests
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

#ifndef FAULTS_H
#define FAULTS_H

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
 * listed in main.c as making worlds of its own. */
typedef struct {
  const char* name;
  int (*run)(raptor_world* world);
} fault_test;

#define TEST_END { NULL, NULL }


/* Fault injection, in inject.c.  The wrapped functions have no test
 * context argument, so the state is global: run one case at a time, reset
 * its observations and disarm injection before unrelated cleanup. */
extern int remaining;        /* Countdown to the next failure, zero disables it */
extern int injected;         /* The requested fault actually occurred */
extern int logs;             /* Error and fatal messages seen by count_logs() */
extern int located;          /* Messages that had a URI and line number 2 */

/* One-shot faults select a particular call when counting all allocations
 * would also include unrelated work.  A test arms one by setting its
 * member, and the wrapper of the call clears it: one that is still set
 * afterwards was never reached.  reset_faults() clears them all at once.
 *
 * A new one needs a member here, a wrapper in inject.c and a --wrap
 * option in Makefile.am and CMakeLists.txt. */
struct fault_triggers {
  size_t token_size;    /* malloc() of exactly this size */
  raptor_parser* abort_parser; /* Abort this at that malloc(), which then
                                * succeeds, in place of failing */
  int resize;           /* realloc() */
  int namespaces;       /* raptor_new_namespaces() */
  int format;           /* raptor_namespace_format_as_xml() */
  int context;          /* xmlCreatePushParserCtxt() */
  int text;             /* xmlNewText() */
  int chunk;            /* xmlParseChunk(), which then returns what libxml
                         * does when it has no memory */
  int entity;           /* xmlParseCtxtExternalEntity(), likewise.  With 2
                         * the call is made, and the first node that
                         * libxml allocates in it fails */
  int prefs;            /* xsltNewSecurityPrefs(), in a GRDDL build */
  int curl_header;      /* curl_slist_append(), the Nth call from here */
  int curl_option;      /* curl_easy_setopt() of this CURLOPT_ value,
                         * which then returns curl_result */
  int curl_result;
  size_t xml_least;     /* What libxml allocates for itself: see */
  size_t xml_exact;     /* hook_xml_allocator() */
};
extern struct fault_triggers armed;

/* The allocations that libxml makes for itself go through pointers that
 * it keeps, where the linker cannot redirect them.  hook_xml_allocator()
 * points them at functions of the harness, or back at what they were.
 * Those functions pass every call on to the allocator that libxml had.
 * While they are hooked, the next allocation of at least armed.xml_least
 * bytes fails, or the next of exactly armed.xml_exact bytes.  Choosing by
 * size picks an allocation that every libxml makes and that it survives
 * the failure of; counting them would depend on the version. */
int hook_xml_allocator(int on);

/* Countdown to a failed write by the stream handlers below */
extern int writes_remaining;

/* How often the GRDDL parser set up and tore down libxslt, which it
 * does for the whole process.  Both stay 0 in a build without GRDDL. */
extern int grddl_setups;
extern int grddl_teardowns;

/* Disarm every fault and clear what was observed, between tests */
void reset_faults(void);

/* Whether the allocations that libxml makes for itself reach the
 * wrappers, where the tests cannot tell them from those of the library */
int wrappers_reach_libxml(void);


/* Handlers and input, in support.c */
void count_logs(void* data, raptor_log_message* message);

/* The start of the text of the last error that count_logs() saw, and
 * how many errors it saw after an allocation had been failed.  They are
 * in inject.c with the rest of what reset_faults() clears. */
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
raptor_sequence* load_graph(raptor_world* world, raptor_uri* base,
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

/* Checks shared by the tests of more than one format, in
 * parser_sweeps.c and serializer_sweeps.c */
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


/* The tests of each part of the library, one file each.  A file whose
 * tests need a parser or a serializer that the build does not have
 * gives a table with no tests in it: the condition is at its top. */
extern const fault_test tests_world[];
extern const fault_test tests_term[];
extern const fault_test tests_www[];
extern const fault_test tests_iostream[];
extern const fault_test tests_serializer[];
extern const fault_test tests_rdfxml_serializer[];
extern const fault_test tests_sax2[];
extern const fault_test tests_rdfxml[];
extern const fault_test tests_rss[];
extern const fault_test tests_rss_serializer[];
extern const fault_test tests_ntriples[];
extern const fault_test tests_json[];
extern const fault_test tests_turtle[];
extern const fault_test tests_turtle_lexer[];
extern const fault_test tests_turtle_serializer[];
extern const fault_test tests_rdfa[];
extern const fault_test tests_grddl[];

#endif
