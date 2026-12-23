/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * turtle_serializer.c - Fault injection tests of the Turtle serializer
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

/* These tests need the Turtle serializer and the Turtle parser that
 * loads their graph.  A build without one of them has the empty table
 * at the end of this file. */
#if defined(RAPTOR_SERIALIZER_TURTLE) && defined(RAPTOR_PARSER_TURTLE)

/* Internal entry points of the statically linked library */
typedef struct raptor_turtle_writer_s raptor_turtle_writer;
raptor_turtle_writer* raptor_new_turtle_writer(raptor_world*, raptor_uri*, int,
                                               raptor_namespace_stack*,
                                               raptor_iostream*, int);
void raptor_free_turtle_writer(raptor_turtle_writer*);
int raptor_turtle_writer_namespace_prefix(raptor_turtle_writer*, raptor_namespace*);


/* Only construction: see sweep_serializer() */
static int
test_sweep(raptor_world* world)
{
  return sweep_serializer(world, "turtle", NULL);
}

static int
test_namespaces(raptor_world* world)
{
  return check_namespaces(world, "turtle");
}

static int
test_statement(raptor_world* world)
{
  return sweep_operation(world, TURTLE_STATEMENT);
}

/* The statement is written relative to a base URI */
static int
test_flush(raptor_world* world)
{
  return sweep_operation(world, TURTLE_FLUSH);
}

static int
test_end(raptor_world* world)
{
  return sweep_operation(world, TURTLE_END);
}

static int
test_collection(raptor_world* world)
{
  return sweep_operation(world, TURTLE_COLLECTION);
}


/* A write that fails anywhere in a prefix declaration must be reported,
 * including the plain text around the namespace URI. */
static int
test_prefix(raptor_world* world)
{
  static const raptor_iostream_handler handler = {
    2, NULL, NULL, fail_write_byte, fail_write_bytes, NULL, NULL, NULL
  };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/s");
  raptor_namespace_stack* nstack = raptor_new_namespaces(world, 1);
  raptor_namespace* ns = NULL;
  int index;
  int failed = 0;

  if(nstack)
    ns = raptor_new_namespace(nstack, (const unsigned char*)"ex",
                              (const unsigned char*)"http://example.org/ns#", 0);
  if(!ns || !base) {
    if(ns)
      raptor_free_namespace(ns);
    if(nstack)
      raptor_free_namespaces(nstack);
    if(base)
      raptor_free_uri(base);
    return 1;
  }
  for(index = 1; !failed; index++) {
    raptor_iostream* io = raptor_new_iostream_from_handler(world, NULL, &handler);
    raptor_turtle_writer* writer = NULL;
    int rc = 1;

    logs = injected = 0;
    if(io)
      writer = raptor_new_turtle_writer(world, base, 0, nstack, io, 0);
    if(writer) {
      writes_remaining = index;
      rc = raptor_turtle_writer_namespace_prefix(writer, ns);
      writes_remaining = 0;
      raptor_free_turtle_writer(writer);
    }
    if(io)
      raptor_free_iostream(io);
    if(!writer || logs || !!rc != injected || (!injected && index == 1)) {
      fprintf(stderr, "Turtle prefix write %d failed (rc %d injected %d)\n",
              index, rc, injected);
      failed = 1;
    }
    if(!injected)
      break;
  }
  raptor_free_namespace(ns);
  raptor_free_namespaces(nstack);
  raptor_free_uri(base);
  return failed;
}


/* A namespace can be declared with no URI, as xmlns="" does for the
 * default one of an XML document that is being written out again.  It
 * names nothing that these formats could declare a prefix for.  It is
 * passed over and is no failure: the document is written, with the
 * declarations of the namespaces that do have a URI. */
static int
check_empty_namespace(raptor_world* world, const char* name)
{
  raptor_uri* uri = raptor_new_uri(world, (const unsigned char*)"http://example.org/ns#");
  raptor_statement* statement = new_test_statement(world);
  raptor_serializer* ser = raptor_new_serializer(world, name);
  void* document = NULL;
  size_t length = 0;
  int failed = 1;

  if(uri && statement && ser) {
    logs = 0;
    failed = raptor_serializer_start_to_string(ser, NULL, &document, &length) ||
             raptor_serializer_set_namespace(ser, NULL, NULL) ||
             raptor_serializer_set_namespace(ser, uri, (const unsigned char*)"ex") ||
             raptor_serializer_serialize_statement(ser, statement) ||
             raptor_serializer_serialize_end(ser) || logs || !document ||
             !strstr((const char*)document, "@prefix ex: <http://example.org/ns#>") ||
             strstr((const char*)document, "@prefix : ");
  }
  if(failed)
    fprintf(stderr, "Namespace with no URI failed for %s (logs %d, document "
            "%s)\n", name, logs, document ? (const char*)document : "NULL");
  if(ser)
    raptor_free_serializer(ser);
  if(document)
    raptor_free_memory(document);
  if(statement)
    raptor_free_statement(statement);
  if(uri)
    raptor_free_uri(uri);
  return failed;
}

static int
test_empty_namespace(raptor_world* world)
{
  if(check_empty_namespace(world, "turtle"))
    return 1;
  /* a build can leave mKR out */
  if(!raptor_world_is_serializer_name(world, "mkr"))
    return 0;
  return check_empty_namespace(world, "mkr");
}


static int
test_reuse(raptor_world* world)
{
  static const unsigned char first[] =
    "<http://example.org/s1> <http://example.org/p1> \"one\" , [ <http://example.org/q> 1 ] .";
  static const unsigned char second[] =
    "<http://example.org/s2> <http://example.org/p2> <http://example.org/o2> .";

  return check_serializer_reuse(world, "turtle", first, second);
}


/* The end of a document can fail without the stream knowing: a URI is
 * written after its opening bracket, and making its relative form
 * allocates.  A document started to a string must then leave the string
 * and its length empty, not hold the part that was written. */
static int
test_string_end(raptor_world* world)
{
  enum { limit = 400 };
  raptor_statement* statement = new_test_statement(world);
  int index;
  int failed = !statement;

  for(index = 1; !failed; index++) {
    raptor_serializer* ser = raptor_new_serializer(world, "turtle");
    void* output = NULL;
    size_t length = 0;
    int rc;

    if(!ser || index > limit ||
       raptor_serializer_start_to_string(ser, statement->subject->value.uri,
                                         &output, &length) ||
       raptor_serializer_serialize_statement(ser, statement)) {
      if(ser)
        raptor_free_serializer(ser);
      fprintf(stderr, "Turtle string end sweep stopped at %d\n", index);
      failed = 1;
      break;
    }
    injected = logs = 0;
    remaining = index;
    rc = raptor_serializer_serialize_end(ser);
    remaining = 0;
    raptor_free_serializer(ser);
    if(logs || !!rc != injected || (!injected && index == 1) ||
       (rc ? (output != NULL || length != 0) : (!output || !length))) {
      fprintf(stderr, "Turtle string end allocation %d failed (rc %d)\n",
              index, rc);
      failed = 1;
    }
    if(output)
      raptor_free_memory(output);
    if(!injected)
      break;
  }
  if(statement)
    raptor_free_statement(statement);
  return failed;
}


/* The mKR writer turns a result set into a relation.  It goes by the
 * names of the predicates to do that, which it gets by making a qname of
 * each.  A qname that cannot be allocated must fail the document: taken
 * for a predicate that has no qname, it is written out in full, the
 * relation loses its header or its rows and the document still ends
 * well.  So fail each allocation of the end of a document in turn.  A
 * pass may still succeed, since other qnames are optional, but then the
 * relation must be whole: its lines in their order, and one row.
 *
 * The writer counts the columns and rows of a relation as it goes.  A
 * serializer that writes a second document must count from nothing
 * again, so both documents of a reused one are compared with the first
 * document here. */
static int
test_mkr_resultset(raptor_world* world)
{
  static const unsigned char doc[] =
    "@prefix rs: <http://jena.hpl.hp.com/2003/03/result-set#> .\n"
    "<http://example.org/results> a rs:ResultSet ; rs:size 1 ;\n"
    "  rs:resultVariable \"x\" ;\n"
    "  rs:solution [ a rs:ResultSolution ;\n"
    "    rs:binding [ rs:variable \"x\" ; rs:value \"one\" ] ] .\n";
  static const char relation[] =
    "result is relation with format = csv ;\n"
    "begin relation result ;\n"
    "x ;\n"
    "one ;\n"
    "end relation result ;\n";
  char* expected = NULL;
  raptor_serializer* reused = NULL;
  int pass;
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_uri* rs = raptor_new_uri(world,
    (const unsigned char*)"http://jena.hpl.hp.com/2003/03/result-set#");
  int failed = !base || !rs;
  int index;

  /* mKR can be left out of a build that has Turtle */
  if(!raptor_world_is_serializer_name(world, "mkr")) {
    if(base)
      raptor_free_uri(base);
    if(rs)
      raptor_free_uri(rs);
    return 0;
  }

  /* allocation 0 is none: the document as it should be */
  for(index = 0; !failed; index++) {
    raptor_serializer* ser = raptor_new_serializer(world, "mkr");
    void* document = NULL;
    size_t size = 0;
    int rc = 0;

    if(!ser ||
       raptor_serializer_set_namespace(ser, rs, (const unsigned char*)"rs") ||
       raptor_serializer_start_to_string(ser, base, &document, &size) ||
       add_graph(world, ser, base, doc))
      failed = 1;
    else {
      logs = injected = 0;
      remaining = index;
      rc = raptor_serializer_serialize_end(ser);
      remaining = 0;
      failed = (rc && !injected) || logs || (rc && document) ||
               (!rc && !document);
      if(!rc && !failed) {
        const char* row = strstr((const char*)document, "one ;");
        if(!strstr((const char*)document, relation) ||
           strstr(row + 1, "one ;"))
          failed = 1;
      }
    }
    if(!index && !failed) {
      expected = (char*)document;
      document = NULL;
    }
    if(failed)
      fprintf(stderr, "mKR result set failed at allocation %d of the end "
              "(rc %d, injected %d, logs %d, document %s)\n", index, rc,
              injected, logs, document ? (const char*)document : "not stored");
    if(ser)
      raptor_free_serializer(ser);
    if(document)
      raptor_free_memory(document);
    if(index && !injected)
      break;
  }

  if(!failed) {
    reused = raptor_new_serializer(world, "mkr");
    if(!reused ||
       raptor_serializer_set_namespace(reused, rs, (const unsigned char*)"rs"))
      failed = 1;
  }
  for(pass = 0; pass < 2 && !failed; pass++) {
    void* document = NULL;
    size_t size = 0;

    if(raptor_serializer_start_to_string(reused, base, &document, &size) ||
       add_graph(world, reused, base, doc) ||
       raptor_serializer_serialize_end(reused) ||
       !document || strcmp((const char*)document, expected)) {
      fprintf(stderr, "mKR result set %d of a reused serializer is %s\n",
              pass + 1, document ? (const char*)document : "not stored");
      failed = 1;
    }
    if(document)
      raptor_free_memory(document);
  }
  if(reused)
    raptor_free_serializer(reused);
  if(expected)
    raptor_free_memory(expected);
  if(base)
    raptor_free_uri(base);
  if(rs)
    raptor_free_uri(rs);
  return failed;
}


/* The functions that write one term in Turtle to a stream of the caller
 * have no end of a document to report a lost write at, so their own
 * result has to: a term that the stream refused part of used to return
 * success.  So fail each allocation of writing a literal, whose datatype
 * has no prefix, to a string stream.  A write that had a failure must
 * say so, and the function that returns the string must return none.
 * A write with no failure gives the term. */
static int
test_term_write(raptor_world* world)
{
  static const char* const texts[3] = {
    "\"v\"^^<http://example.org/dt>", "\"v\"^^<http://example.org/dt>",
    "<http://example.org/dt>"
  };
  raptor_namespace_stack* nstack = raptor_new_namespaces(world, 1);
  raptor_uri* datatype = raptor_new_uri(world, (const unsigned char*)"http://example.org/dt");
  raptor_term* term = NULL;
  int failed;
  int mode;

  if(datatype)
    term = raptor_new_term_from_literal(world, (const unsigned char*)"v",
                                        datatype, NULL);
  failed = !nstack || !term;
  /* The literal to a stream and to a new string, then a URI to a
   * stream, which has a function of its own */
  for(mode = 0; mode < 3 && !failed; mode++) {
    const char* expected = texts[mode];
    int index;

    for(index = 1; !failed; index++) {
      void* string = NULL;
      int rc;

      if(mode == 1) {
        injected = logs = 0;
        remaining = index;
        string = raptor_term_to_turtle_string(term, nstack, NULL);
        remaining = 0;
        rc = !string;
      } else {
        size_t length = 0;
        raptor_iostream* io = raptor_new_iostream_to_string(world, &string,
                                                            &length, NULL);
        if(!io) {
          failed = 1;
          break;
        }
        injected = logs = 0;
        remaining = index;
        if(mode)
          rc = raptor_uri_turtle_write(world, io, datatype, nstack, NULL);
        else
          rc = raptor_term_turtle_write(io, term, nstack, NULL);
        remaining = 0;
        raptor_free_iostream(io);
      }
      if(rc ? !injected
            : (injected || !string || strcmp((char*)string, expected))) {
        fprintf(stderr, "Term write %d allocation %d failed (rc %d, injected "
                "%d, string %s)\n", mode, index, rc, injected,
                string ? (char*)string : "NULL");
        failed = 1;
      }
      if(string)
        raptor_free_memory(string);
      if(!injected)
        break;
    }
  }
  if(term)
    raptor_free_term(term);
  if(datatype)
    raptor_free_uri(datatype);
  if(nstack)
    raptor_free_namespaces(nstack);
  return failed;
}


const fault_test tests_turtle_serializer[] = {
  { "sweep", test_sweep },
  { "namespaces", test_namespaces },
  { "statement", test_statement },
  { "flush", test_flush },
  { "end", test_end },
  { "collection", test_collection },
  { "prefix", test_prefix },
  { "empty-namespace", test_empty_namespace },
  { "reuse", test_reuse },
  { "string-end", test_string_end },
  { "mkr-resultset", test_mkr_resultset },
  { "term-write", test_term_write },
  TEST_END
};

#else

/* A build without one of those formats has none of these tests */
const fault_test tests_turtle_serializer[] = { TEST_END };

#endif
