/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue142.c - Raptor tests for GitHub issue 142
 * Allocation and output failures are not reported to the caller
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
 * Regression tests for https://github.com/dajobe/raptor/issues/142
 *
 * This file holds the fault injection, the checks that several formats
 * share and the runner.  The tests of each part of the library are in a
 * file of their own, issue142_<part>.c, which exports a table of them.
 *
 * To add a test, write a function that takes the world and returns
 * non-zero on failure, and add it to the table at the end of its file.
 * To add a file, also declare its table in issue142.h, list it in suites[]
 * below and add the file to Makefile.am and CMakeLists.txt.
 *
 * Run from a configured build tree with libxml2, the RDF/XML, Turtle and
 * RSS parsers, and the RDF/XML, abbreviated RDF/XML, Turtle, RSS 1.0 and
 * Atom serializers.  The linker must support GNU ld's --wrap option.
 * Builds with memory signing are not covered: the Autotools build leaves
 * the test out of them.
 *
 *   make -C tests/bugs raptor_issue142_test
 *   tests/bugs/raptor_issue142_test [SUITE [TEST]]
 *   valgrind --leak-check=full --error-exitcode=1 \
 *     tests/bugs/raptor_issue142_test
 *
 * For CMake, build and run the test from the build directory.
 *
 *   cmake --build . --target raptor_issue142_test
 *   ctest -R '^bugs.issue142$' --output-on-failure
 *
 * Valgrind only reports a leak-free run when the library is compiled with
 * -DLEXER_ALLOC_TRACKING.  Without it the Turtle sweeps leak the blocks
 * that Flex loses when one of its own allocations fails; see
 * turtle_lexer.l.  The test passes either way.
 *
 * How to read a sweep
 *
 * Each pass repeats an operation with a fresh parser, serializer or world.
 * Pass N fails the Nth wrapped allocation in the part under test.  The
 * first pass that reaches the end without injecting a failure is the
 * success case.  Allocation numbers are local to the operation and build.
 * To trace a reported number, run the one test by naming its suite and
 * test on the command line and stop in it at that index.  Then break in
 * fail_allocation() when remaining is 1 and inspect the call stack to
 * find the allocation that failed.
 *
 * For required allocations, callers must observe failure through the API
 * without receiving an error about their input.  Tests of malformed input
 * also check that real diagnostics still reach the log handler.  Valgrind
 * checks what the return codes cannot tell us about partially built objects
 * and their cleanup.
 *
 * The linker redirects unresolved references in the linked objects from
 * foo to __wrap_foo.  A wrapper calls __real_foo to let a request through.
 * This covers calls from the static Raptor implementation, but cannot
 * intercept allocations internal to shared libraries such as libxml2.
 * Keep the wrapper lists in Makefile.am and CMakeLists.txt in sync.
 */

#include "issue142.h"

#include <libxml/parser.h>


int remaining;
int injected;
int logs;
int located;
size_t token_size;
raptor_parser* abort_parser;
int fail_resize;
int fail_namespaces;
int fail_format;
int fail_context;
int fail_text;
int fail_chunk;
int fail_entity;
size_t fail_xml_least;
size_t fail_xml_exact;
int fail_prefs;
char log_text[160];
int late_logs;
int writes_remaining;
int grddl_setups;
int grddl_teardowns;

static int statement_failed; /* Saved by the void statement callbacks */


xmlParserCtxtPtr __real_xmlCreatePushParserCtxt(xmlSAXHandlerPtr, void*,
                                                const char*, int, const char*);
xmlParserCtxtPtr __wrap_xmlCreatePushParserCtxt(xmlSAXHandlerPtr, void*,
                                                const char*, int, const char*);
xmlNodePtr __real_xmlNewText(const xmlChar*);
xmlNodePtr __wrap_xmlNewText(const xmlChar*);
int __real_xmlParseChunk(xmlParserCtxtPtr, const char*, int, int);
int __wrap_xmlParseChunk(xmlParserCtxtPtr, const char*, int, int);
int __real_xmlParseCtxtExternalEntity(xmlParserCtxtPtr, const xmlChar*,
                                      const xmlChar*, xmlNodePtr*);
int __wrap_xmlParseCtxtExternalEntity(xmlParserCtxtPtr, const xmlChar*,
                                      const xmlChar*, xmlNodePtr*);
unsigned char* __real_raptor_namespace_format_as_xml(const raptor_namespace*, size_t*);
unsigned char* __wrap_raptor_namespace_format_as_xml(const raptor_namespace*, size_t*);

xmlParserCtxtPtr
__wrap_xmlCreatePushParserCtxt(xmlSAXHandlerPtr sax, void* data,
                               const char* chunk, int size, const char* filename)
{
  if(fail_context) {
    fail_context = 0;
    injected = 1;
    return NULL;
  }
  return __real_xmlCreatePushParserCtxt(sax, data, chunk, size, filename);
}

xmlNodePtr
__wrap_xmlNewText(const xmlChar* content)
{
  if(fail_text) {
    fail_text = 0;
    injected = 1;
    return NULL;
  }
  return __real_xmlNewText(content);
}

int
__wrap_xmlParseChunk(xmlParserCtxtPtr context, const char* chunk, int size,
                     int terminate)
{
  if(fail_chunk) {
    fail_chunk = 0;
    injected = 1;
    return XML_ERR_NO_MEMORY;
  }
  return __real_xmlParseChunk(context, chunk, size, terminate);
}

int
__wrap_xmlParseCtxtExternalEntity(xmlParserCtxtPtr context, const xmlChar* url,
                                  const xmlChar* id, xmlNodePtr* list)
{
  if(fail_entity == 1) {
    fail_entity = 0;
    injected = 1;
    if(list)
      *list = NULL;
    return XML_ERR_NO_MEMORY;
  }
  if(fail_entity) {
    int rc;
    fail_entity = 0;
    fail_xml_exact = sizeof(xmlNode);
    rc = __real_xmlParseCtxtExternalEntity(context, url, id, list);
    fail_xml_exact = 0;
    return rc;
  }
  return __real_xmlParseCtxtExternalEntity(context, url, id, list);
}

unsigned char*
__wrap_raptor_namespace_format_as_xml(const raptor_namespace* ns, size_t* length)
{
  if(fail_format) {
    fail_format = 0;
    injected = 1;
    return NULL;
  }
  return __real_raptor_namespace_format_as_xml(ns, length);
}

static int fail_allocation(void);
void* __real_realloc(void*, size_t);
void* __wrap_realloc(void*, size_t);

#ifdef RAPTOR_PARSER_GRDDL
int __real_raptor_init_parser_grddl_common(raptor_world*);
int __wrap_raptor_init_parser_grddl_common(raptor_world*);
void __real_raptor_terminate_parser_grddl_common(raptor_world*);
void __wrap_raptor_terminate_parser_grddl_common(raptor_world*);

int
__wrap_raptor_init_parser_grddl_common(raptor_world* world)
{
  grddl_setups++;
  return __real_raptor_init_parser_grddl_common(world);
}

void
__wrap_raptor_terminate_parser_grddl_common(raptor_world* world)
{
  grddl_teardowns++;
  __real_raptor_terminate_parser_grddl_common(world);
}

/* libxslt allocates these with its own allocator, out of reach of the
 * malloc() wrapper.  The type is opaque here to keep libxslt's headers
 * out of the tests. */
void* __real_xsltNewSecurityPrefs(void);
void* __wrap_xsltNewSecurityPrefs(void);

void*
__wrap_xsltNewSecurityPrefs(void)
{
  if(fail_prefs) {
    fail_prefs = 0;
    injected = 1;
    return NULL;
  }
  return __real_xsltNewSecurityPrefs();
}
#endif

void*
__wrap_realloc(void* ptr, size_t size)
{
  if(fail_resize) {
    fail_resize = 0;
    injected = 1;
    return NULL;
  }
  return fail_allocation() ? NULL : __real_realloc(ptr, size);
}

raptor_namespace_stack* __real_raptor_new_namespaces(raptor_world*, int);
raptor_namespace_stack* __wrap_raptor_new_namespaces(raptor_world*, int);
int __wrap_raptor_term_print_as_ntriples(const raptor_term*, FILE*);

/* Debug term printing allocates a temporary stream unrelated to output. */
int
__wrap_raptor_term_print_as_ntriples(const raptor_term* term, FILE* stream)
{
  return 0;
}

raptor_namespace_stack*
__wrap_raptor_new_namespaces(raptor_world* world, int defaults)
{
  if(fail_namespaces) {
    fail_namespaces = 0;
    injected = 1;
    return NULL;
  }
  return __real_raptor_new_namespaces(world, defaults);
}

void* __real_malloc(size_t size);
void* __real_calloc(size_t count, size_t size);
unsigned char* __real_xmlStrdup(const unsigned char* value);
void* __wrap_malloc(size_t size);
void* __wrap_calloc(size_t count, size_t size);
unsigned char* __wrap_xmlStrdup(const unsigned char* value);

/* Decrement before testing so index 1 fails the first call.  Leaving the
 * counter at zero lets recovery and cleanup allocate normally. */
static int
fail_allocation(void)
{
  if(remaining && !--remaining) {
    injected = 1;
    return 1;
  }
  return 0;
}

void*
__wrap_malloc(size_t size)
{
  if(token_size && size == token_size) {
    token_size = 0;
    injected = 1;
    if(!abort_parser)
      return NULL;
    /* Stand in for an application that aborts the parse while the
     * scanner is making a token, which it then completes */
    raptor_parser_parse_abort(abort_parser);
    abort_parser = NULL;
  }
  return fail_allocation() ? NULL : __real_malloc(size);
}

void*
__wrap_calloc(size_t count, size_t size)
{
  return fail_allocation() ? NULL : __real_calloc(count, size);
}

unsigned char*
__wrap_xmlStrdup(const unsigned char* value)
{
  return fail_allocation() ? NULL : __real_xmlStrdup(value);
}

static int
fail_xml_allocation(size_t size)
{
  if(fail_xml_least && size >= fail_xml_least)
    fail_xml_least = 0;
  else if(fail_xml_exact && size == fail_xml_exact)
    fail_xml_exact = 0;
  else
    return 0;
  injected = 1;
  return 1;
}

/* The allocator that libxml had before it was hooked.  The hooks fail
 * an allocation or pass it on to these, so a block is always made and
 * freed by the same allocator, whichever that is, hooked or not. */
static xmlFreeFunc saved_free;
static xmlMallocFunc saved_malloc;
static xmlMallocFunc saved_atomic;
static xmlReallocFunc saved_realloc;
static xmlStrdupFunc saved_strdup;

static void*
xml_malloc(size_t size)
{
  return fail_xml_allocation(size) ? NULL : saved_malloc(size);
}

static void*
xml_atomic(size_t size)
{
  return fail_xml_allocation(size) ? NULL : saved_atomic(size);
}

static void*
xml_realloc(void* ptr, size_t size)
{
  return fail_xml_allocation(size) ? NULL : saved_realloc(ptr, size);
}

static char*
xml_strdup(const char* string)
{
  return fail_xml_allocation(strlen(string) + 1) ? NULL : saved_strdup(string);
}

static void
xml_free(void* ptr)
{
  saved_free(ptr);
}

int
hook_xml_allocator(int on)
{
  int rc;

  if(!on) {
    if(!saved_malloc)
      return 1;
    rc = xmlGcMemSetup(saved_free, saved_malloc, saved_atomic, saved_realloc,
                       saved_strdup);
    saved_malloc = NULL;
    return rc;
  }
  /* Hooked twice, the hooks would pass each allocation on to themselves */
  if(saved_malloc)
    return 1;
  if(xmlGcMemGet(&saved_free, &saved_malloc, &saved_atomic, &saved_realloc,
                 &saved_strdup)) {
    saved_malloc = NULL;
    return 1;
  }
  rc = xmlGcMemSetup(xml_free, xml_malloc, xml_atomic, xml_realloc,
                     xml_strdup);
  if(rc)
    saved_malloc = NULL;
  return rc;
}

static void reset_faults(void);

/* Whether the allocations that libxml makes for itself reach the
 * wrappers.  They do when libxml is linked into the program as an
 * archive, since the linker then redirects its calls along with those
 * of the library.  A sweep would fail allocations inside libxml and
 * take what libxml reports about them for a fault of the library. */
static int
wrappers_reach_libxml(void)
{
  void* block;
  int reached;

  reset_faults();
  remaining = 1;
  block = xmlMalloc(1);
  reached = injected;
  if(block)
    xmlFree(block);
  reset_faults();
  return reached;
}

static void
reset_faults(void)
{
  remaining = injected = logs = located = 0;
  token_size = 0;
  fail_resize = fail_namespaces = fail_format = fail_context = 0;
  fail_text = fail_chunk = fail_entity = 0;
  fail_xml_least = fail_xml_exact = 0;
  log_text[0] = '\0';
  late_logs = 0;
  writes_remaining = 0;
  statement_failed = 0;
}


void
count_logs(void* data, raptor_log_message* message)
{
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR) {
    logs++;
    if(injected)
      late_logs++;
    log_text[0] = '\0';
    if(message->text)
      strncat(log_text, message->text, sizeof(log_text) - 1);
  }
  if(message->locator && message->locator->uri && message->locator->line == 2)
    located++;
}

/* Whether the errors of a pass that had an allocation fail are wrong.
 * Those logged before the failure are not.  One logged after it takes
 * the failure for an error in the input, with one exception: the
 * allocation was for the message of an error that the input does have.
 * That error is still reported, in the words of libxml alone: they are
 * all of the message of the pass with no failure, @expected, that comes
 * after the kind of error that the library puts first. */
int
check_late_logs(const char* expected)
{
  static const char kind[] = "error: ";
  const char* words = strstr(expected, kind);

  if(!late_logs)
    return 0;
  return late_logs != 1 || !words || !words[sizeof(kind) - 1] ||
         strcmp(words + sizeof(kind) - 1, log_text);
}

void
count_statement(void* data, raptor_statement* statement)
{
  int* count = (int*)data;
  (*count)++;
}

/* Both callbacks count down the same sequence of writes.  The block
 * handler returns a count or -1, whereas the byte handler returns a status. */
int
fail_write_bytes(void* data, const void* ptr, size_t size, size_t nmemb)
{
  if(writes_remaining && !--writes_remaining) {
    injected = 1;
    return -1;
  }
  return (int)nmemb;
}

int
fail_write_byte(void* data, const int byte)
{
  if(writes_remaining && !--writes_remaining) {
    injected = 1;
    return 1;
  }
  return 0;
}


/* The Turtle input doubles as a graph for the serializers.  Keep the RSS
 * channel and item sequence so both feed writers have data to emit, and
 * a date on each so the Atom writer does not fill in the current time,
 * which would differ between two passes that are compared. */
const unsigned char turtle_doc[] =
  "@prefix ex: <http://example.org/ns#> .\n"
  "@prefix rss: <http://purl.org/rss/1.0/> .\n"
  "@prefix atom: <http://www.w3.org/2005/Atom> .\n"
  "@prefix dc: <http://purl.org/dc/elements/1.1/> .\n"
  "<http://example.org/feed> a rss:channel ; rss:title \"Feed\" ; rss:link <http://example.org/> ;\n"
  "  rss:description \"desc\" ; dc:date \"2026-01-01T00:00:00Z\" ;\n"
  "  rss:items [ a <http://www.w3.org/1999/02/22-rdf-syntax-ns#Seq> ;\n"
  "    <http://www.w3.org/1999/02/22-rdf-syntax-ns#_1> <http://example.org/item1> ] .\n"
  "<http://example.org/item1> a rss:item ; rss:title \"Item\"@en ; rss:link <http://example.org/item1> ;\n"
  "  dc:creator \"me\" ; dc:date \"2026-01-02T00:00:00Z\" ;\n"
  "  ex:extra \"more\"@en , \"1\"^^ex:dt , <http://example.org/other> .\n"
  "<http://example.org/s> ex:p \"\"\"long\nliteral\"\"\" , 12 , 1.5 , true , \"x\"^^ex:dt ;\n"
  "  ex:list ( <http://example.org/one> \"two\" [ ex:q _:b1 ] ) ; ex:r _:b1 , <rel> .\n"
  "_:b1 ex:name \"blank\" .\n";

/* A statement for the tests of single operations.  Its subject URI also
 * serves them as a base URI. */
raptor_statement*
new_test_statement(raptor_world* world)
{
  return raptor_new_statement_from_nodes(world,
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/s"),
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/p"),
    raptor_new_term_from_literal(world, (const unsigned char*)"xyz", NULL,
                                 (const unsigned char*)"en"), NULL);
}

/* Feed parsed triples directly into the serializer.  The parser cannot
 * return a callback error, so add_graph() checks it after parsing. */
static void
add_statement(void* data, raptor_statement* statement)
{
  if(raptor_serializer_serialize_statement((raptor_serializer*)data, statement))
    statement_failed = 1;
}

static void
store_statement(void* data, raptor_statement* statement)
{
  raptor_statement* copy = raptor_statement_copy(statement);
  if(!copy || raptor_sequence_push((raptor_sequence*)data, copy))
    statement_failed = 1;
}

static int
parse_graph(raptor_world* world, raptor_uri* base, const unsigned char* doc,
            void* data, raptor_statement_handler handler)
{
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  int rc;
  if(!parser)
    return 1;
  statement_failed = 0;
  raptor_parser_set_statement_handler(parser, data, handler);
  rc = raptor_parser_parse_start(parser, base) ||
       raptor_parser_parse_chunk(parser, doc, strlen((const char*)doc), 1);
  raptor_free_parser(parser);
  return rc || statement_failed || logs;
}

/* Give the serializer the statements of a Turtle document.  This is for
 * building input before a fault is armed: it does not test the parser. */
int
add_graph(raptor_world* world, raptor_serializer* ser, raptor_uri* base,
          const unsigned char* doc)
{
  return parse_graph(world, base, doc, ser, add_statement);
}

/* The same statements kept for later, so that a sweep of a serializer
 * counts the serializer's allocations and not those of the Turtle parser. */
static raptor_sequence*
load_graph(raptor_world* world, raptor_uri* base, const unsigned char* doc)
{
  raptor_sequence* graph;
  graph = raptor_new_sequence((raptor_data_free_handler)raptor_free_statement, NULL);
  if(graph && parse_graph(world, base, doc, graph, store_statement)) {
    raptor_free_sequence(graph);
    graph = NULL;
  }
  return graph;
}


/* What a document that was read back holds: how many statements, and a
 * sum over their terms that does not depend on the order they came in. */
struct graph_digest {
  int count;
  unsigned long sum;
  int embedded;    /* Statements of @count that an Atom feed embeds */
};

#define DIGEST_START 2166136261UL
#define DIGEST_STEP(hash, value) (((hash) ^ (unsigned long)(value)) * 16777619UL)

static unsigned long
digest_bytes(unsigned long hash, const unsigned char* bytes)
{
  if(bytes) {
    for(; *bytes; bytes++)
      hash = DIGEST_STEP(hash, *bytes);
  }
  /* Keep adjacent strings apart */
  return DIGEST_STEP(hash, 0xff);
}

static unsigned long
digest_term(unsigned long hash, raptor_term* term)
{
  if(!term)
    return DIGEST_STEP(hash, 0xfe);
  hash = DIGEST_STEP(hash, term->type);
  if(term->type == RAPTOR_TERM_TYPE_URI)
    hash = digest_bytes(hash, raptor_uri_as_string(term->value.uri));
  else if(term->type == RAPTOR_TERM_TYPE_LITERAL) {
    raptor_uri* datatype = term->value.literal.datatype;
    hash = digest_bytes(hash, term->value.literal.string);
    hash = digest_bytes(hash, term->value.literal.language);
    hash = digest_bytes(hash, datatype ? raptor_uri_as_string(datatype) : NULL);
  }
  /* The reader makes up blank node labels, so those are left out */
  return hash;
}

static void
digest_from(struct graph_digest* digest, unsigned long hash,
            raptor_statement* statement)
{
  hash = digest_term(hash, statement->subject);
  hash = digest_term(hash, statement->predicate);
  hash = digest_term(hash, statement->object);
  digest->count++;
  digest->sum += hash;
}

static void
digest_statement(void* data, raptor_statement* statement)
{
  digest_from((struct graph_digest*)data, DIGEST_START, statement);
}

/* A statement of a block that a feed embeds starts from the hash of the
 * identifier of the feed or entry that holds the block, so the same
 * statement in a block of another owner adds something else to the sum. */
struct owned_digest {
  struct graph_digest* digest;
  unsigned long owner;
};

static void
digest_owned_statement(void* data, raptor_statement* statement)
{
  struct owned_digest* owned = (struct owned_digest*)data;
  digest_from(owned->digest, owned->owner, statement);
}


struct sweep_pass {
  int count;
  const parser_sweep* extra;
};

static void
sweep_statement(void* data, raptor_statement* statement)
{
  struct sweep_pass* pass = (struct sweep_pass*)data;
  pass->count++;
  if(pass->extra && pass->extra->handler)
    pass->extra->handler(pass->extra->data, statement);
}

/* Split the input across token and element boundaries.  Always send EOF
 * after a successful start, even when a data chunk failed.  On the pass
 * with no injected fault, @extra can check the output as well as the
 * return code so a parser that silently drops the rest of its input
 * cannot pass. */
int
sweep_parser(raptor_world* world, const char* name, const unsigned char* doc,
             const parser_sweep* extra)
{
  int index;
  size_t len = strlen((const char*)doc);
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  if(!base)
    return 1;
  for(index = 1; ; index++) {
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc;
    int started;
    struct sweep_pass pass;
    size_t offset;
    if(!parser) {
      raptor_free_uri(base);
      return 1;
    }
    pass.count = 0;
    pass.extra = extra;
    if(extra && extra->data)
      memset(extra->data, 0, extra->size);
    raptor_parser_set_statement_handler(parser, &pass, sweep_statement);
    if(extra && extra->option >= 0)
      raptor_parser_set_option(parser, (raptor_option)extra->option, NULL, 1);
    logs = injected = 0;
    remaining = index;
    rc = raptor_parser_parse_start(parser, base);
    started = !rc;
    if(!rc) {
      int chunk_rc = 0;
      int unreported;
      int before;
      for(offset = 0; offset < len && !chunk_rc && !injected;) {
        size_t n = len - offset;
        if(n > 127)
          n = 127;
        chunk_rc = raptor_parser_parse_chunk(parser, doc + offset, n, 0);
        offset += n;
      }
      /* The call in which an allocation failed must say so itself: a
       * caller told to carry on would send the rest of its input.  The
       * EOF after a failed chunk is judged on its own, and must fail
       * without delivering anything more. */
      unreported = injected && !chunk_rc;
      before = pass.count;
      rc = raptor_parser_parse_chunk(parser, NULL, 0, 1);
      if(unreported || (chunk_rc && (!rc || pass.count != before))) {
        remaining = 0;
        fprintf(stderr, "%s parse failure at allocation %d was %s\n", name,
                index, unreported ? "not reported where it happened" :
                                    "lost at EOF");
        raptor_free_parser(parser);
        raptor_free_uri(base);
        return 1;
      }
    }
    remaining = 0;
    if(rc && started) {
      /* A failure in any chunk, or in the work done after the last
       * one, must stay failed and deliver nothing more. */
      int before = pass.count;
      if(!raptor_parser_parse_chunk(parser, NULL, 0, 1) || pass.count != before) {
        fprintf(stderr, "%s parse failure at allocation %d was not latched\n",
                name, index);
        raptor_free_parser(parser);
        raptor_free_uri(base);
        return 1;
      }
    }
    /* Restarting RSS also exercises cleanup of data on open SAX elements. */
    if(rc && !strcmp(name, "rss-tag-soup"))
      raptor_parser_parse_start(parser, base);
    raptor_free_parser(parser);
    if(!injected && extra && extra->check && extra->check(extra->data, pass.count))
      rc = 1;
    if(logs || !!rc != injected) {
      fprintf(stderr, "%s parse failed at allocation %d (rc %d logs %d)\n",
              name, index, rc, logs);
      raptor_free_uri(base);
      return 1;
    }
    if(!injected)
      break;
  }
  raptor_free_uri(base);
  return 0;
}


/* Both RDF/XML literals and XHTML in Atom require a nested XML writer.
 * Target its namespace operations after the outer parser has started. */
int
check_writer_parser(raptor_world* world, const char* name, const unsigned char* doc)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 0;
  int mode;

  for(mode = 0; mode < 4; mode++) {
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc;

    if(!parser || !base) {
      if(parser)
        raptor_free_parser(parser);
      failed = 1;
      break;
    }
    injected = logs = 0;
    /* Fail the first allocation of the start, which is the SAX
     * namespace table unless the parser prepares something of its own
     * before it, then the writer's own namespace stack and namespace
     * formatting inside an XML literal.  Finally parse normally. */
    remaining = mode == 0;
    rc = raptor_parser_parse_start(parser, base);
    remaining = 0;
    if(!rc) {
      fail_namespaces = mode == 1;
      fail_format = mode == 2;
      rc = raptor_parser_parse_chunk(parser, doc, strlen((const char*)doc), 1);
      fail_namespaces = fail_format = 0;
    }
    raptor_free_parser(parser);
    if(logs || !!rc != injected || injected != (mode != 3)) {
      fprintf(stderr, "%s parser mode %d failed (rc %d injected %d logs %d)\n",
              name, mode, rc, injected, logs);
      failed = 1;
    }
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Input that is cut short must be diagnosed, but not when an allocation
 * failed first.  The failures of the parsers built on SAX2 come from
 * handlers that libxml calls part way through the single chunk.  The rest
 * of that chunk is cut short, which libxml must not get to report.
 *
 * One allocation is for the message of that diagnostic itself.  The
 * input is cut short all the same when that one fails, and the pass says
 * so in the words of libxml alone: see check_late_logs(). */
int
check_truncated_parse(raptor_world* world, const char* name,
                      const unsigned char* doc)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  size_t len = strlen((const char*)doc);
  char expected[sizeof(log_text)];
  int index;
  int failed = 1;

  /* The first pass, at index 0, has no failure */
  for(index = 0; base; index++) {
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc;
    if(!parser)
      break;
    logs = injected = late_logs = 0;
    log_text[0] = '\0';
    rc = raptor_parser_parse_start(parser, base);
    if(!rc) {
      remaining = index;
      rc = raptor_parser_parse_chunk(parser, doc, len, 1);
      remaining = 0;
    }
    raptor_free_parser(parser);
    if(!index) {
      if(!rc || logs != 1)
        break;
      strcpy(expected, log_text);
      continue;
    }
    if(!injected) {
      failed = !rc || logs != 1 || index == 1;
      break;
    }
    if(!rc || check_late_logs(expected)) {
      fprintf(stderr, "Truncated %s allocation %d rc %d logs %d\n",
              name, index, rc, logs);
      break;
    }
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The entry element that the text at @at is inside, or NULL when it is
 * in the feed itself. */
static const char*
enclosing_entry(const char* from, const char* at)
{
  static const char entry_open[] = "<entry";
  const char* entry = NULL;
  const char* next;
  const char* close;

  for(next = strstr(from, entry_open); next && next < at;
      next = strstr(next + 1, entry_open))
    entry = next;
  if(!entry)
    return NULL;
  close = strstr(entry, "</entry>");
  return (close && close < at) ? NULL : entry;
}

/* The Atom writer embeds the triples that are not part of a feed as
 * RDF/XML property elements inside at:md elements, which the feed reader
 * skips.  Read each block back with the namespaces and the base that the
 * feed element declares, and add its statements to @digest.  Each one is
 * hashed with the atom:id of the feed or entry that encloses the block,
 * so a block that moved to another owner changes the sum.  Returns
 * non-zero if a block cannot be read. */
static int
digest_embedded(raptor_world* world, raptor_uri* base, const char* doc,
                size_t length, struct graph_digest* digest)
{
  static const char feed_open[] = "<feed";
  static const char md_open[] = "<at:md>";
  static const char md_close[] = "</at:md>";
  static const char id_open[] = "<id>";
  static const char head[] = "<rdf:RDF";
  static const char node[] = "><rdf:Description>";
  static const char tail[] = "</rdf:Description></rdf:RDF>";
  const char* feed = strstr(doc, feed_open);
  const char* feed_end = feed ? strchr(feed, '>') : NULL;
  const char* md;
  const char* end = doc;
  char* buffer;
  int failed = 0;

  if(!feed_end)
    return 1;
  feed += sizeof(feed_open) - 1;
  buffer = (char*)malloc(length + sizeof(head) + sizeof(node) + sizeof(tail));
  if(!buffer)
    return 1;
  while(!failed && (md = strstr(end, md_open))) {
    const char* content = md + sizeof(md_open) - 1;
    const char* entry = enclosing_entry(feed_end, md);
    const char* id;
    raptor_parser* parser;
    struct owned_digest owned;
    int before = digest->count;
    char* p = buffer;

    /* The owner's atom:id is the first one directly inside it */
    for(id = strstr(entry ? entry : feed_end, id_open); id;
        id = strstr(id + 1, id_open)) {
      if(enclosing_entry(feed_end, id) == entry)
        break;
    }
    end = strstr(content, md_close);
    if(!end || !id) {
      failed = 1;
      break;
    }
    owned.digest = digest;
    owned.owner = DIGEST_START;
    for(id += sizeof(id_open) - 1; *id && *id != '<'; id++)
      owned.owner = DIGEST_STEP(owned.owner, *id);
    owned.owner = DIGEST_STEP(owned.owner, 0xff);

    memcpy(p, head, sizeof(head) - 1);
    p += sizeof(head) - 1;
    memcpy(p, feed, (size_t)(feed_end - feed));
    p += feed_end - feed;
    memcpy(p, node, sizeof(node) - 1);
    p += sizeof(node) - 1;
    memcpy(p, content, (size_t)(end - content));
    p += end - content;
    memcpy(p, tail, sizeof(tail) - 1);
    p += sizeof(tail) - 1;

    parser = raptor_new_parser(world, "rdfxml");
    if(parser)
      raptor_parser_set_statement_handler(parser, &owned, digest_owned_statement);
    if(!parser || raptor_parser_parse_start(parser, base) ||
       raptor_parser_parse_chunk(parser, (const unsigned char*)buffer,
                                 (size_t)(p - buffer), 1))
      failed = 1;
    if(parser)
      raptor_free_parser(parser);
    digest->embedded += digest->count - before;
  }
  free(buffer);
  return failed;
}


/* Check the reader of embedded blocks itself.  Two feeds that differ only
 * in which owner holds which block must not compare equal, whether two
 * blocks swapped their contents or the block of an entry moved out of it
 * to the feed. */
int
check_embedded_digest(raptor_world* world)
{
#define FEED_HEAD "<feed xmlns=\"http://www.w3.org/2005/Atom\"" \
  " xmlns:at=\"http://purl.org/syndication/atomtriples/1\"" \
  " xmlns:dc=\"http://purl.org/dc/elements/1.1/\"" \
  " xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">" \
  "<id>http://example.org/feed</id>"
#define BLOCK(text) "<at:md><dc:subject>" text "</dc:subject></at:md>"
#define ENTRY_HEAD "<entry><id>http://example.org/entry</id>"
  static const char* const docs[3] = {
    FEED_HEAD BLOCK("one") ENTRY_HEAD BLOCK("two") "</entry></feed>",
    /* the blocks swapped */
    FEED_HEAD BLOCK("two") ENTRY_HEAD BLOCK("one") "</entry></feed>",
    /* the block of the entry moved to the feed */
    FEED_HEAD BLOCK("one") ENTRY_HEAD "</entry>" BLOCK("two") "</feed>"
  };
#undef FEED_HEAD
#undef BLOCK
#undef ENTRY_HEAD
  struct graph_digest found[3];
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = !base;
  int i;

  logs = 0;
  for(i = 0; i < 3 && !failed; i++) {
    found[i].count = found[i].embedded = 0;
    found[i].sum = 0;
    failed = digest_embedded(world, base, docs[i], strlen(docs[i]), &found[i]) ||
             found[i].embedded != 2 || logs;
  }
  if(!failed)
    failed = found[0].sum == found[1].sum || found[0].sum == found[2].sum ||
             found[1].sum == found[2].sum;
  if(failed)
    fprintf(stderr, "Embedded blocks of %d feeds read alike or not at all "
            "(logs %d)\n", i, logs);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Serialize @graph to a string, failing allocation @index if that is not
 * 0.  When @digest is given and a document was written, read it back and
 * record what it holds, with a count of -1 if it cannot be read.
 *
 * The counter covers construction, serialization and finalizing the
 * string.  The caller owns the stream, so check both serialize_end() and
 * write_end() before inspecting the result. */
static int
serialize_graph(raptor_world* world, const char* name, const char* triples,
                raptor_uri* base, raptor_sequence* graph, int index,
                struct graph_digest* digest)
{
  raptor_serializer* ser;
  void* output = NULL;
  size_t length = 0;
  int rc;

  remaining = index;
  ser = raptor_new_serializer(world, name);
  rc = !ser;
  if(ser && strcmp(name, "turtle")) {
    raptor_iostream* io = raptor_new_iostream_to_string(world, &output, &length, NULL);
    int i;
    rc = !io ||
         (triples && raptor_serializer_set_option(ser, RAPTOR_OPTION_RSS_TRIPLES,
                                                  triples, 0)) ||
         raptor_serializer_start_to_iostream(ser, base, io);
    for(i = 0; !rc && i < raptor_sequence_size(graph); i++) {
      raptor_statement* statement = (raptor_statement*)raptor_sequence_get_at(graph, i);
      rc = raptor_serializer_serialize_statement(ser, statement);
    }
    rc = rc || raptor_serializer_serialize_end(ser) ||
         raptor_iostream_write_end(io) || !output || !length;
    remaining = 0;
    if(io)
      raptor_free_iostream(io);
  }
  remaining = 0;
  if(ser)
    raptor_free_serializer(ser);
  if(!rc && digest) {
    raptor_parser* parser;
    parser = raptor_new_parser(world, strcmp(name, "atom") ? "rdfxml" : "rss-tag-soup");
    digest->count = 0;
    digest->sum = 0;
    digest->embedded = 0;
    if(parser) {
      raptor_parser_set_statement_handler(parser, digest, digest_statement);
      /* An rdf: attribute written without its namespace is a fault here */
      raptor_parser_set_option(parser, RAPTOR_OPTION_ALLOW_NON_NS_ATTRIBUTES,
                               NULL, 0);
    }
    if(!parser || raptor_parser_parse_start(parser, base) ||
       raptor_parser_parse_chunk(parser, (const unsigned char*)output, length, 1))
      digest->count = -1;
    if(parser)
      raptor_free_parser(parser);
    if(digest->count >= 0 && !strcmp(name, "atom") &&
       digest_embedded(world, base, (const char*)output, length, digest))
      digest->count = -1;
  }
  if(output)
    raptor_free_memory(output);
  return rc;
}


/* Sweep a serializer over the statements of turtle_doc.
 *
 * For Turtle only sweep construction here.  Failing an optional QName
 * abbreviation can legitimately produce a full IRI and succeed.  Use
 * sweep_operation() for specific Turtle output operations where failure
 * is required, including collection output and relative references.
 *
 * The feed writers take an option to embed the triples that are not part
 * of the feed format, as RDF/XML made by a nested abbreviating serializer.
 * That one has optional steps too: without a QName for a type it declares
 * another prefix for the same namespace.  So in these modes a pass may
 * succeed after an injected failure, provided that what it wrote reads
 * back as the same statements as the pass with no failure. */
int
sweep_serializer(raptor_world* world, const char* name, const char* triples)
{
  int index;
  int failed = 1;
  struct graph_digest expected = { 0, 0, 0 };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_sequence* graph = NULL;

  logs = injected = 0;
  if(base)
    graph = load_graph(world, base, turtle_doc);
  if(!graph)
    index = 0;
  else if(triples &&
          (serialize_graph(world, name, triples, base, graph, 0, &expected) ||
           expected.count <= 0 || logs ||
           (!strcmp(name, "atom") && expected.embedded <= 0))) {
    fprintf(stderr, "%s %s serializer output could not be read back\n", name, triples);
    index = 0;
  } else
    index = 1;
  for(; index; index++) {
    struct graph_digest found = { 0, 0, 0 };
    int rc;
    int bad;
    logs = injected = 0;
    rc = serialize_graph(world, name, triples, base, graph, index,
                         triples ? &found : NULL);
    if(triples && !rc)
      bad = found.count != expected.count || found.sum != expected.sum ||
            found.embedded != expected.embedded;
    else
      bad = !!rc != injected;
    if(logs || bad) {
      fprintf(stderr, "%s%s%s serializer failed at allocation %d (rc %d logs %d)\n",
              name, triples ? " " : "", triples ? triples : "", index, rc, logs);
      break;
    }
    if(!injected) {
      failed = 0;
      break;
    }
  }
  if(graph)
    raptor_free_sequence(graph);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Exercise one operation at allocation index N.  A non-zero return here
 * means the test failed.  Inside the test, a non-zero API result (rc)
 * is expected exactly when a fault was injected.
 *
 * Build the input before arming the counter.  A sink removes string
 * buffering from the count so that statement storage, flush and final
 * output can be tested independently. */
static int
run_operation(raptor_world* world, raptor_statement* statement,
              enum operation op, int index)
{
  const char* name = op <= RDFXML_END ? "rdfxml" :
                     op == ABBREV_END ? "rdfxml-abbrev" : "turtle";
  raptor_uri* base = op >= TURTLE_FLUSH ? statement->subject->value.uri : NULL;
  raptor_serializer* ser = raptor_new_serializer(world, name);
  raptor_iostream* io = raptor_new_iostream_to_sink(world);
  int rc;
  int bad_end = 0;

  if(!ser || !io ||
     (op == ABBREV_END &&
      raptor_serializer_set_namespace(ser, statement->predicate->value.uri,
                                      (const unsigned char*)"ex")) ||
     raptor_serializer_start_to_iostream(ser, base, io) ||
     (op >= TURTLE_FLUSH &&
      raptor_serializer_serialize_statement(ser, statement)) ||
     (op == TURTLE_COLLECTION && add_graph(world, ser, base,
        (const unsigned char*)"<s> <list> ( <one> \"two\"^^<datatype> ) ."))) {
    if(ser)
      raptor_free_serializer(ser);
    if(io)
      raptor_free_iostream(io);
    return 1;
  }
  remaining = index;
  if(op == RDFXML_STATEMENT || op == TURTLE_STATEMENT)
    rc = raptor_serializer_serialize_statement(ser, statement);
  else if(op == TURTLE_FLUSH)
    rc = raptor_serializer_flush(ser);
  else
    rc = raptor_serializer_serialize_end(ser);
  remaining = 0;
  if(op == TURTLE_FLUSH && rc) {
    /* A flush that failed part way has already written some of the
     * graph.  Another flush and the end must report that and write
     * nothing, rather than write the graph again. */
    unsigned long written = raptor_iostream_tell(io);
    if(!raptor_serializer_flush(ser) || raptor_iostream_tell(io) != written ||
       !raptor_serializer_serialize_end(ser) ||
       raptor_iostream_tell(io) != written)
      bad_end = 1;
  } else if(op == RDFXML_STATEMENT || op == TURTLE_STATEMENT) {
    /* A statement that could not be serialized is missing from the
     * document, so its end must fail too although nothing fails there */
    if(!raptor_serializer_serialize_end(ser) != !rc)
      bad_end = 1;
  } else if(op == TURTLE_FLUSH)
    raptor_serializer_serialize_end(ser);
  raptor_free_serializer(ser);
  raptor_free_iostream(io);
  return logs || bad_end || (!!rc != injected);
}

/* Fail each allocation of one serializer operation in turn.  The first
 * must be reachable and the pass with no failure must come. */
int
sweep_operation(raptor_world* world, enum operation op)
{
  enum { limit = 200 };
  raptor_statement* statement = new_test_statement(world);
  int index;
  int failed = 1;

  if(!statement)
    return 1;
  for(index = 1; index <= limit; index++) {
    injected = logs = 0;
    if(run_operation(world, statement, op, index) || (!injected && index == 1)) {
      fprintf(stderr, "Operation %d allocation %d failed (logs %d)\n",
              (int)op, index, logs);
      break;
    }
    if(!injected) {
      failed = 0;
      break;
    }
  }
  if(index > limit)
    fprintf(stderr, "Operation %d never reached its success case\n", (int)op);
  raptor_free_statement(statement);
  return failed;
}


/* Isolate namespace registration from allocations made by the writer
 * when it eventually emits the declaration.  A serializer starts with
 * room for several namespaces, so register enough of them that the
 * list has to grow while a fault is armed. */
int
check_namespaces(raptor_world* world, const char* name)
{
  enum { count = 20, limit = 500 };
  raptor_uri* uris[count];
  char prefixes[count][8];
  int index;
  int i;
  int failed = 0;

  for(i = 0; i < count; i++) {
    char uri_string[40];
    sprintf(uri_string, "http://example.org/ns%d#", i);
    sprintf(prefixes[i], "p%d", i);
    uris[i] = raptor_new_uri(world, (const unsigned char*)uri_string);
    if(!uris[i])
      failed = 1;
  }
  for(index = 1; !failed; index++) {
    raptor_serializer* ser = raptor_new_serializer(world, name);
    int rc = 0;
    if(!ser) {
      failed = 1;
      break;
    }
    if(index > limit) {
      fprintf(stderr, "%s namespace sweep never reached its success case\n",
              name);
      raptor_free_serializer(ser);
      failed = 1;
      break;
    }
    injected = logs = 0;
    remaining = index;
    for(i = 0; i < count && !rc; i++)
      rc = raptor_serializer_set_namespace(ser, uris[i],
                                           (const unsigned char*)prefixes[i]);
    remaining = 0;
    raptor_free_serializer(ser);
    if(logs || !!rc != injected || (!injected && index == 1)) {
      fprintf(stderr, "%s namespace allocation %d failed (rc %d logs %d)\n",
              name, index, rc, logs);
      failed = 1;
    }
    if(!injected)
      break;
  }
  for(i = 0; i < count; i++) {
    if(uris[i])
      raptor_free_uri(uris[i]);
  }
  return failed;
}


/* Each document from a reused serializer holds its own statements only,
 * whether the document before it ended, was abandoned with statements
 * stored or written, or failed while it was being written.  Mode 0
 * learns what a new serializer writes for the second document. */
int
check_serializer_reuse(raptor_world* world, const char* name,
                       const unsigned char* first, const unsigned char* second)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int is_turtle = !strcmp(name, "turtle");
  /* RDF/XML writes each statement as it arrives, after a header */
  int is_rdfxml = !strcmp(name, "rdfxml");
  void* expected = NULL;
  size_t expected_length = 0;
  int mode;
  int failed = !base;

  for(mode = 0; mode < 4 && !failed; mode++) {
    raptor_serializer* ser = raptor_new_serializer(world, name);
    raptor_iostream* io = raptor_new_iostream_to_sink(world);
    void* output = NULL;
    size_t length = 0;

    logs = injected = 0;
    failed = !ser || !io;
    if(!failed && mode)
      failed = raptor_serializer_start_to_iostream(ser, base, io);
    if(!failed && mode == 3 && is_rdfxml) {
      /* fails while formatting a namespace for its header, which
       * leaves the root element unwritten */
      fail_format = 1;
      failed = !add_graph(world, ser, base, first) || !injected || logs;
      fail_format = 0;
    } else if(!failed && mode)
      failed = add_graph(world, ser, base, first);
    if(!failed && mode == 1)
      failed = raptor_serializer_serialize_end(ser);
    if(!failed && mode == 3 && !is_rdfxml) {
      /* Turtle fails while writing what it stored, the others while
       * formatting a namespace for the document they build at the end. */
      if(is_turtle) {
        remaining = 1;
        failed = !raptor_serializer_flush(ser);
        remaining = 0;
      } else {
        fail_format = 1;
        failed = !raptor_serializer_serialize_end(ser);
        fail_format = 0;
      }
      failed = failed || !injected || logs;
    }
    if(!failed)
      failed = raptor_serializer_start_to_string(ser, base, &output, &length) ||
               add_graph(world, ser, base, second) ||
               raptor_serializer_serialize_end(ser) || !output || !length;
    if(!failed && !mode) {
      expected = output;
      expected_length = length;
      output = NULL;
    } else if(!failed)
      failed = length != expected_length || memcmp(output, expected, length);
    if(failed)
      fprintf(stderr, "%s serializer reuse mode %d failed\n", name, mode);
    if(ser)
      raptor_free_serializer(ser);
    if(io)
      raptor_free_iostream(io);
    if(output)
      raptor_free_memory(output);
  }
  if(expected)
    raptor_free_memory(expected);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The tests in the order that the library was fixed.  Freeing a world
 * cleans up libxml2's global state, so tests that make worlds of their own
 * cannot run while the shared one is open: they are given none. */
static const struct {
  const char* name;
  const issue142_test* tests;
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
    const issue142_test* test;

    if(suite_name && strcmp(suite_name, suites[i].name))
      continue;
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

  if(suite_name && !total) {
    fprintf(stderr, "%s: No test is named %s%s%s\n", program, suite_name,
            test_name ? " " : "", test_name ? test_name : "");
    return 1;
  }
  printf("%s: %d regression test%s, %d failed\n", program, total,
         total == 1 ? "" : "s", failures);
  return failures != 0;
}
