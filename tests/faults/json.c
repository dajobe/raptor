/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * json.c - Fault injection tests of the RDF/JSON parser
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
 * The parser reported allocations that failed as errors in the content:
 * https://github.com/dajobe/raptor/issues/176
 */

#include "faults.h"

/* These tests need the RDF/JSON parser.  A build without it, such as one
 * without YAJL, has the empty table at the end of this file. */
#ifdef RAPTOR_PARSER_JSON

#include <yajl/yajl_parse.h>

#ifdef HAVE_YAJL2
#define YAJL_LEN size_t
#define YAJL_ALLOC_PARAMS yajl_alloc_funcs* funcs
#define YAJL_CONFIG_ARG
#else
#define YAJL_LEN unsigned int
#define YAJL_ALLOC_PARAMS const yajl_parser_config* config, \
                          const yajl_alloc_funcs* funcs
#define YAJL_CONFIG_ARG config,
#endif


/*
 * YAJL makes its own allocations with functions that the parser gives it,
 * and uses the result without looking at it.  It crashes when one fails,
 * which the library cannot prevent, so the sweeps have to leave those
 * allocations alone.  This wrapper of yajl_alloc() puts functions between
 * the two that stop the countdown while they call those of the parser.
 */

yajl_handle __real_yajl_alloc(const yajl_callbacks*, YAJL_ALLOC_PARAMS, void*);
yajl_handle __wrap_yajl_alloc(const yajl_callbacks*, YAJL_ALLOC_PARAMS, void*);
unsigned char* __real_yajl_get_error(yajl_handle, int, const unsigned char*,
                                     YAJL_LEN);
unsigned char* __wrap_yajl_get_error(yajl_handle, int, const unsigned char*,
                                     YAJL_LEN);

/* One-shot faults of the two calls, which return NULL */
static int fail_handle;
static int fail_message;

static const yajl_alloc_funcs* parser_funcs;

static void*
exempt_malloc(void* ctx, YAJL_LEN size)
{
  int saved = remaining;
  void* ptr;
  remaining = 0;
  ptr = parser_funcs->malloc(ctx, size);
  remaining = saved;
  return ptr;
}

static void*
exempt_realloc(void* ctx, void* ptr, YAJL_LEN size)
{
  int saved = remaining;
  remaining = 0;
  ptr = parser_funcs->realloc(ctx, ptr, size);
  remaining = saved;
  return ptr;
}

static void
exempt_free(void* ctx, void* ptr)
{
  parser_funcs->free(ctx, ptr);
}

yajl_handle
__wrap_yajl_alloc(const yajl_callbacks* callbacks, YAJL_ALLOC_PARAMS, void* ctx)
{
  yajl_alloc_funcs exempt;

  if(fail_handle) {
    fail_handle = 0;
    injected = 1;
    return NULL;
  }
  /* YAJL copies the structure */
  parser_funcs = funcs;
  exempt.malloc = exempt_malloc;
  exempt.realloc = exempt_realloc;
  exempt.free = exempt_free;
  exempt.ctx = funcs->ctx;
  return __real_yajl_alloc(callbacks, YAJL_CONFIG_ARG &exempt, ctx);
}

unsigned char*
__wrap_yajl_get_error(yajl_handle handle, int verbose,
                      const unsigned char* text, YAJL_LEN length)
{
  if(fail_message) {
    fail_message = 0;
    injected = 1;
    return NULL;
  }
  return __real_yajl_get_error(handle, verbose, text, length);
}


#define S "http://example.org/s"
#define P "http://example.org/p"
#define URI_TERM(value) "{\"type\":\"uri\",\"value\":\"" value "\"}"
#define TRIPLE(n, object) \
  "{\"subject\":" URI_TERM(S n) ",\"predicate\":" URI_TERM(P n) \
  ",\"object\":" object "}"
#define TRIPLES(content) "{\"triples\":[" content "]}"
#define OBJECT(content) "{\"" S "\":{\"" P "\":[{" content "}]}}"

/* Every kind of term.  The strings differ so that each URI is allocated
 * and not found among those that the world has. */
#define OBJECTS \
  "{\"type\":\"literal\",\"value\":\"typed\"," \
    "\"datatype\":\"http://example.org/dt\"}," \
  "{\"type\":\"literal\",\"value\":\"tagged\",\"lang\":\"en\"}," \
  "{\"type\":\"literal\",\"value\":\"pl\\u0061in\",\"lang\":\"\"," \
    "\"datatype\":\"\"}," \
  "{\"type\":\"bnode\",\"value\":\"_:o\"}," \
  URI_TERM("http://example.org/o")

static const char resources_doc[] =
  "{\"" S "\":{\"" P "\":[" OBJECTS "]},"
  "\"_:s\":{\"" P "2\":[" URI_TERM("http://example.org/o2") "]}}";

static const char triples_doc[] = TRIPLES(
  TRIPLE("1", "{\"type\":\"literal\",\"value\":\"typed\","
              "\"datatype\":\"http://example.org/dt\"}") ","
  TRIPLE("2", "{\"type\":\"literal\",\"value\":\"tagged\",\"lang\":\"en\"}") ","
  TRIPLE("3", "{\"type\":\"literal\",\"value\":\"plain\"}") ","
  TRIPLE("4", "{\"type\":\"bnode\",\"value\":\"_:o\"}") ","
  TRIPLE("5", URI_TERM("http://example.org/o")) ","
  TRIPLE("6", URI_TERM("http://example.org/o2")));

#define N_STATEMENTS 6


/* What was seen of a document.  A literal that lost its datatype or its
 * language to a failed allocation would be delivered as a plain one. */
typedef struct {
  int statements;
  int typed;
  int tagged;
  int plain;
  int wrong;
} json_counts;

static void
count_json(void* data, raptor_statement* statement)
{
  json_counts* counts = (json_counts*)data;
  const char* value;
  const char* language;
  raptor_uri* datatype;

  counts->statements++;
  if(statement->object->type != RAPTOR_TERM_TYPE_LITERAL)
    return;
  value = (const char*)statement->object->value.literal.string;
  language = (const char*)statement->object->value.literal.language;
  datatype = statement->object->value.literal.datatype;
  if(!strcmp(value, "typed") && datatype && !language)
    counts->typed++;
  else if(!strcmp(value, "tagged") && !datatype && language)
    counts->tagged++;
  else if(!strcmp(value, "plain") && !datatype && !language)
    counts->plain++;
  else
    counts->wrong++;
}

static int
all_counted(const json_counts* counts)
{
  return counts->statements == N_STATEMENTS && counts->typed == 1 &&
         counts->tagged == 1 && counts->plain == 1 && !counts->wrong;
}

static int
check_json(void* data, int count)
{
  return !all_counted((json_counts*)data);
}

static int
sweep_json(raptor_world* world, const char* doc)
{
  json_counts counts;
  parser_sweep extra = { -1, count_json, NULL, sizeof(counts), check_json };

  extra.data = &counts;
  return sweep_parser(world, "json", (const unsigned char*)doc, &extra);
}

static int
test_resources(raptor_world* world)
{
  return sweep_json(world, resources_doc);
}

static int
test_triples(raptor_world* world)
{
  return sweep_json(world, triples_doc);
}


/* Send a document in chunks of @size bytes, the last of them final.  Stop
 * after a chunk that fails, as a caller does. */
static int
parse_json(raptor_parser* parser, const char* doc, size_t size)
{
  size_t len = strlen(doc);
  size_t offset;
  int rc = 0;

  for(offset = 0; offset < len && !rc; offset += size) {
    size_t n = len - offset;
    if(n > size)
      n = size;
    rc = raptor_parser_parse_chunk(parser, (const unsigned char*)doc + offset,
                                   n, offset + n == len);
  }
  return rc;
}

/* Fail each allocation of a document, then use the parser again.  What
 * the failed parse left behind must not turn up in the next document. */
static int
sweep_reuse(raptor_world* world, const char* doc, size_t size)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = !base;
  int index;

  for(index = 1; !failed; index++) {
    raptor_parser* parser = raptor_new_parser(world, "json");
    json_counts counts;
    int was_injected;
    int rc = 0;

    if(!parser) {
      failed = 1;
      break;
    }
    memset(&counts, 0, sizeof(counts));
    raptor_parser_set_statement_handler(parser, &counts, count_json);
    logs = injected = 0;
    failed = raptor_parser_parse_start(parser, base);
    if(!failed) {
      remaining = index;
      rc = parse_json(parser, doc, size);
      remaining = 0;
      failed = !!rc != injected || logs || counts.wrong ||
               (injected ? counts.statements >= N_STATEMENTS :
                           !all_counted(&counts));
    }
    was_injected = injected;
    if(!failed && was_injected) {
      /* The parse stays failed */
      int before = counts.statements;
      failed = !raptor_parser_parse_chunk(parser, (const unsigned char*)" ",
                                          1, 0) ||
               !raptor_parser_parse_chunk(parser, NULL, 0, 1) ||
               logs || counts.statements != before;
    }
    if(!failed) {
      memset(&counts, 0, sizeof(counts));
      failed = raptor_parser_parse_start(parser, base) ||
               parse_json(parser, doc, size) || logs || !all_counted(&counts);
    }
    if(failed)
      fprintf(stderr, "json allocation %d in chunks of %d: rc %d logs %d "
              "statements %d\n", index, (int)size, rc, logs,
              counts.statements);
    raptor_free_parser(parser);
    if(!was_injected)
      break;
  }
  if(base)
    raptor_free_uri(base);
  /* A sweep that failed nothing has tested nothing */
  return failed || index == 1;
}

static int
test_reuse(raptor_world* world)
{
  return sweep_reuse(world, resources_doc, sizeof(resources_doc)) ||
         sweep_reuse(world, triples_doc, sizeof(triples_doc)) ||
         sweep_reuse(world, resources_doc, 1) ||
         sweep_reuse(world, triples_doc, 1);
}


#define TEN "aaaaaaaaaa"
#define FIFTY TEN TEN TEN TEN TEN

/* Content with an error, and the start of what is reported about it.
 * There is one message, except that YAJL repeats what it finds wrong with
 * the syntax when it is told of the end of the content. */
static const struct {
  const char* doc;
  const char* message;
  int logs;
} errors[] = {
  /* syntax */
  /* YAJL 1 and 2 describe incomplete input differently. */
  { "{\"" S "\":{\"" P "\":[", "YAJL error: ", 1 },
  { "", "YAJL error: ", 1 },
  { "{\"" S "\" 1}", "YAJL error: parse error: ", 2 },
  { "{\"" S "\":?}", "YAJL error: lexical error: ", 2 },
  /* JSON that is not RDF/JSON */
  { OBJECT("\"type\":null"), "Nulls are not valid in RDF/JSON", 1 },
  { OBJECT("\"type\":true"), "Booleans are not valid in RDF/JSON", 1 },
  { OBJECT("\"type\":1"), "Integers are not valid in RDF/JSON", 1 },
  { OBJECT("\"type\":1.5"), "Floats are not valid in RDF/JSON", 1 },
  { OBJECT("\"other\":\"x\""), "Unexpected key name in triple definition", 1 },
  { TRIPLES("{\"other\":{}}"),
    "Unexpected JSON key name in triple definition", 1 },
  { TRIPLES("{}"), "Triple is missing a subject term", 1 },
  { TRIPLES("\"x\""), "Unexpected JSON string", 1 },
  { "[]", "Unexpected start of array", 1 },
  { OBJECT("\"type\":\"uri\""), "No value for term defined", 1 },
  { OBJECT("\"value\":\"x\""), "No type for term defined", 1 },
  /* strings that cannot be URIs */
  { "{\"\\u0000x\":{}}", "Could not create uri from ''", 1 },
  { "{\"" S "\":{\"x\\u0000y\":[]}}", "Could not create uri from 'x'", 1 },
  { OBJECT("\"type\":\"uri\",\"value\":\"\""),
    "Could not create uri from ''", 1 },
  /* literals that cannot be made */
  { OBJECT("\"type\":\"literal\",\"value\":\"x\",\"lang\":\"en\","
           "\"datatype\":\"http://example.org/dt\""),
    "Literal has both a language and a datatype", 1 },
  { OBJECT("\"type\":\"literal\",\"value\":\"x\",\"lang\":\""
           FIFTY FIFTY FIFTY FIFTY FIFTY TEN "\""),
    "Literal language is too long", 1 }
};

#define N_ERRORS ((int)(sizeof(errors) / sizeof(errors[0])))

/* An error in the content is reported, and in the words above, unless an
 * allocation fails before the parser comes to it.  An allocation for the
 * message itself can fail too.  The error is then reported all the same,
 * with "?" for the string from the content. */
static int
test_errors(raptor_world* world)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = !base;
  int i;

  for(i = 0; i < N_ERRORS && !failed; i++) {
    int index;

    for(index = 1; !failed; index++) {
      raptor_parser* parser = raptor_new_parser(world, "json");
      int count = 0;
      int before;
      int rc = 0;

      if(!parser) {
        failed = 1;
        break;
      }
      raptor_parser_set_statement_handler(parser, &count, count_statement);
      logs = injected = 0;
      log_text[0] = '\0';
      failed = raptor_parser_parse_start(parser, base);
      if(!failed) {
        remaining = index;
        rc = raptor_parser_parse_chunk(parser,
                                       (const unsigned char*)errors[i].doc,
                                       strlen(errors[i].doc), 1);
        remaining = 0;
        failed = !rc || count;
        if(!injected || logs)
          failed |= logs != errors[i].logs ||
                    (strncmp(log_text, errors[i].message,
                             strlen(errors[i].message)) &&
                     (!injected ||
                      strcmp(log_text, "Could not create uri from '?'")));
        /* Nothing more is said of a parse that a callback stopped */
        before = logs;
        if(!raptor_parser_parse_chunk(parser, NULL, 0, 1) ||
           (strncmp(errors[i].message, "YAJL", 4) && logs != before))
          failed = 1;
      }
      if(failed)
        fprintf(stderr, "json error %d allocation %d rc %d logs %d "
                "statements %d: %s\n", i, index, rc, logs, count, log_text);
      raptor_free_parser(parser);
      if(!injected)
        break;
    }
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* YAJL gives no parser.  Nothing is wrong with the content, and a caller
 * that sends some all the same gets a failure. */
static int
test_no_handle(raptor_world* world)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "json");
  json_counts counts;
  int pass;
  int failed = !base || !parser;

  /* The second time there is an earlier handle to replace */
  for(pass = 0; pass < 2 && !failed; pass++) {
    memset(&counts, 0, sizeof(counts));
    raptor_parser_set_statement_handler(parser, &counts, count_json);
    injected = 0;
    fail_handle = 1;
    failed = !raptor_parser_parse_start(parser, base) || !injected ||
             !parse_json(parser, resources_doc, sizeof(resources_doc)) ||
             !raptor_parser_parse_chunk(parser, NULL, 0, 1) ||
             logs || counts.statements;
    fail_handle = 0;
    if(!failed)
      failed = raptor_parser_parse_start(parser, base) ||
               parse_json(parser, resources_doc, sizeof(resources_doc)) ||
               logs || !all_counted(&counts);
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* YAJL has no memory for the text of a syntax error, in a chunk and at
 * the end of the content.  The error is there to report all the same. */
static int
test_no_message(raptor_world* world)
{
  static const char prefix[] = "YAJL error: ";
  static const char* const docs[] = { "{]", "{" };
  static const yajl_status expected[] = {
    yajl_status_error,
#ifdef HAVE_YAJL2
    yajl_status_error
#else
    yajl_status_insufficient_data
#endif
  };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "json");
  int failed = !base || !parser;
  int i;

  for(i = 0; i < 2 && !failed; i++) {
    logs = injected = 0;
    failed = raptor_parser_parse_start(parser, base);
    if(!failed) {
      fail_message = 1;
      failed = !raptor_parser_parse_chunk(parser, (const unsigned char*)docs[i],
                                          strlen(docs[i]), i) ||
               !injected || logs != 1 ||
               strncmp(log_text, prefix, sizeof(prefix) - 1) ||
               strcmp(log_text + sizeof(prefix) - 1,
                      yajl_status_to_string(expected[i]));
      fail_message = 0;
    }
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* An application that aborts the parse in the statement handler gets no
 * message and no more statements, in that chunk or after it */
typedef struct {
  raptor_parser* parser;
  int count;
} abort_state;

static void
abort_statement(void* data, raptor_statement* statement)
{
  abort_state* state = (abort_state*)data;
  state->count++;
  raptor_parser_parse_abort(state->parser);
}

static int
test_abort(raptor_world* world)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  abort_state state;
  json_counts counts;
  int failed;

  state.parser = raptor_new_parser(world, "json");
  state.count = 0;
  failed = !base || !state.parser;
  if(!failed) {
    raptor_parser_set_statement_handler(state.parser, &state, abort_statement);
    failed = raptor_parser_parse_start(state.parser, base) ||
             !parse_json(state.parser, triples_doc, sizeof(triples_doc)) ||
             !raptor_parser_parse_chunk(state.parser, NULL, 0, 1) ||
             logs || state.count != 1;
  }
  if(!failed) {
    memset(&counts, 0, sizeof(counts));
    raptor_parser_set_statement_handler(state.parser, &counts, count_json);
    failed = raptor_parser_parse_start(state.parser, base) ||
             parse_json(state.parser, triples_doc, sizeof(triples_doc)) ||
             logs || !all_counted(&counts);
  }
  if(state.parser)
    raptor_free_parser(state.parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


const fault_test tests_json[] = {
  { "json-resources", test_resources },
  { "json-triples", test_triples },
  { "json-reuse", test_reuse },
  { "json-errors", test_errors },
  { "json-no-handle", test_no_handle },
  { "json-no-message", test_no_message },
  { "json-abort", test_abort },
  TEST_END
};

#else

/* A build without the parser has none of these tests */
const fault_test tests_json[] = { TEST_END };

#endif
