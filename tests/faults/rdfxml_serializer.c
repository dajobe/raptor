/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * rdfxml_serializer.c - Fault injection tests of the RDF/XML serializers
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

/* These tests need both RDF/XML serializers, the Turtle parser that
 * loads their graph and the RDF/XML parser that reads their output
 * back.  A build without one of them has the empty table at the end of
 * this file. */
#if defined(RAPTOR_SERIALIZER_RDFXML) && \
    defined(RAPTOR_SERIALIZER_RDFXML_ABBREV) && \
    defined(RAPTOR_PARSER_TURTLE) && defined(RAPTOR_PARSER_RDFXML)


static int
test_sweep(raptor_world* world)
{
  return sweep_serializer(world, "rdfxml", NULL);
}

static int
test_namespaces(raptor_world* world)
{
  return check_namespaces(world, "rdfxml");
}

static int
test_abbrev_namespaces(raptor_world* world)
{
  return check_namespaces(world, "rdfxml-abbrev");
}

static int
test_statement(raptor_world* world)
{
  return sweep_operation(world, RDFXML_STATEMENT);
}

static int
test_end(raptor_world* world)
{
  return sweep_operation(world, RDFXML_END);
}

/* The abbreviating serializer stores its statements and writes the whole
 * document, with a namespace that the caller declared, at the end. */
static int
test_abbrev_end(raptor_world* world)
{
  return sweep_operation(world, ABBREV_END);
}


/* A document from a reused serializer declares its own namespaces and
 * holds its own statements only, whatever became of the document before
 * it.  The abbreviating serializer stores its statements until the end. */
static const unsigned char first_graph[] =
  "<http://example.org/s1> <http://example.org/ns#p1> \"one\" , [ <http://example.org/ns#q> 1 ] .";
static const unsigned char second_graph[] =
  "<http://example.org/s2> <http://example.org/ns#p2> <http://example.org/o2> .";

static int
test_reuse(raptor_world* world)
{
  return check_serializer_reuse(world, "rdfxml", first_graph, second_graph);
}

static int
test_abbrev_reuse(raptor_world* world)
{
  return check_serializer_reuse(world, "rdfxml-abbrev", first_graph,
                                second_graph);
}


/* An XMP packet has no rdf:nodeID, so the end of a document checks that
 * each blank node can be written inside the property that refers to it,
 * and reports a graph that it cannot write.  When the statement that
 * describes a blank node could not be stored, the graph that is left is
 * such a graph, but the application did not give it: the end must fail
 * without that report.  So fail each allocation of that statement.  A
 * pass in which the statement survives the failure must write the same
 * packet as the pass with no failure, and some pass must lose it. */
static int
test_xmp_statement(raptor_world* world)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/doc");
  raptor_statement* refers = raptor_new_statement_from_nodes(world,
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/doc"),
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/ns#p"),
    raptor_new_term_from_blank(world, (const unsigned char*)"b"), NULL);
  raptor_statement* describes = raptor_new_statement_from_nodes(world,
    raptor_new_term_from_blank(world, (const unsigned char*)"b"),
    raptor_new_term_from_uri_string(world, (const unsigned char*)"http://example.org/ns#q"),
    raptor_new_term_from_literal(world, (const unsigned char*)"v", NULL, NULL),
    NULL);
  char* expected = NULL;
  int lost = 0;
  int failed = !base || !refers || !describes;
  int index;

  /* allocation 0 is none: the packet as it should be */
  for(index = 0; !failed; index++) {
    raptor_serializer* ser = raptor_new_serializer(world, "rdfxml-xmp");
    void* document = NULL;
    size_t size = 0;
    int rc = 0;
    int end = 0;

    if(!ser || raptor_serializer_start_to_string(ser, base, &document, &size) ||
       raptor_serializer_serialize_statement(ser, refers))
      failed = 1;
    else {
      logs = injected = 0;
      remaining = index;
      rc = raptor_serializer_serialize_statement(ser, describes);
      remaining = 0;
      end = raptor_serializer_serialize_end(ser);
      failed = logs || (rc && !injected) || !!rc != !!end ||
               (end ? document != NULL : !document);
      if(rc)
        lost = 1;
      if(!failed && !index) {
        expected = (char*)document;
        document = NULL;
      } else if(!failed && document &&
                strcmp((const char*)document, expected))
        failed = 1;
    }
    if(failed)
      fprintf(stderr, "XMP statement allocation %d failed (rc %d, end %d, "
              "injected %d, logs %d)\n", index, rc, end, injected, logs);
    if(ser)
      raptor_free_serializer(ser);
    if(document)
      raptor_free_memory(document);
    if(index && !injected)
      break;
  }
  if(!failed && !lost) {
    fprintf(stderr, "XMP statement was never lost\n");
    failed = 1;
  }
  if(expected)
    raptor_free_memory(expected);
  if(refers)
    raptor_free_statement(refers);
  if(describes)
    raptor_free_statement(describes);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The public functions that write elements return nothing.  A caller
 * of them can ask only the stream whether its document is complete, so
 * a start tag that could not be formatted must fail the stream, and a
 * string stream then stores no document. */
static int
test_writer_stream(raptor_world* world)
{
  void* output = NULL;
  size_t length = 0;
  raptor_uri* uri = raptor_new_uri(world, (const unsigned char*)"http://example.org/ns#");
  raptor_namespace_stack* nstack = raptor_new_namespaces(world, 1);
  raptor_iostream* io = raptor_new_iostream_to_string(world, &output, &length, NULL);
  raptor_namespace* ns = NULL;
  raptor_xml_writer* writer = NULL;
  raptor_xml_element* element = NULL;
  int failed = 1;

  if(uri && nstack && io) {
    ns = raptor_new_namespace_from_uri(nstack, (const unsigned char*)"ex", uri, 0);
    writer = raptor_new_xml_writer(world, nstack, io);
  }
  if(ns)
    element = raptor_new_xml_element_from_namespace_local_name(ns,
                (const unsigned char*)"doc", NULL, NULL);
  logs = injected = 0;
  if(writer && element) {
    armed.format = 1;
    raptor_xml_writer_start_element(writer, element);
    armed.format = 0;
    raptor_xml_writer_end_element(writer, element);
    failed = !injected || !raptor_iostream_write_end(io) || output || length ||
             logs;
  }
  if(writer)
    raptor_free_xml_writer(writer);
  if(element)
    raptor_free_xml_element(element);
  if(io)
    raptor_free_iostream(io);
  if(ns)
    raptor_free_namespace(ns);
  if(nstack)
    raptor_free_namespaces(nstack);
  if(uri)
    raptor_free_uri(uri);
  if(output)
    raptor_free_memory(output);
  return failed;
}


const fault_test tests_rdfxml_serializer[] = {
  { "sweep", test_sweep },
  { "namespaces", test_namespaces },
  { "abbrev-namespaces", test_abbrev_namespaces },
  { "statement", test_statement },
  { "end", test_end },
  { "abbrev-end", test_abbrev_end },
  { "xmp-statement", test_xmp_statement },
  { "writer-stream", test_writer_stream },
  { "reuse", test_reuse },
  { "abbrev-reuse", test_abbrev_reuse },
  TEST_END
};

#else

/* A build without one of those formats has none of these tests */
const fault_test tests_rdfxml_serializer[] = { TEST_END };

#endif
