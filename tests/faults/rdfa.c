/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * rdfa.c - Fault injection tests of the RDFa parser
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
 * The parser and the copy of librdfa that it is built on took a failed
 * allocation for a value that the document does not have, or did not
 * look at the result at all.  The parse crashed, or returned success
 * with statements missing: https://github.com/dajobe/raptor/issues/174
 */

#include "faults.h"

/* These tests need the RDFa parser.  A build without it has the empty
 * table at the end of this file. */
#ifdef RAPTOR_PARSER_RDFA


#define XHTML "http://www.w3.org/1999/xhtml"

/* RDFa 1.0 in XHTML, which the parser recognises from the document type.
 * It has a base, the terms of XHTML, typed and plain and XML literals,
 * a blank node, and predicates that wait for a subject. */
static const unsigned char rdfa10_doc[] =
  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
  "<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML+RDFa 1.0//EN\"\n"
  " \"http://www.w3.org/MarkUp/DTD/xhtml-rdfa-1.dtd\">\n"
  "<html xmlns=\"" XHTML "\"\n"
  " xmlns:dc=\"http://purl.org/dc/elements/1.1/\"\n"
  " xmlns:foaf=\"http://xmlns.com/foaf/0.1/\"\n"
  " xmlns:xsd=\"http://www.w3.org/2001/XMLSchema#\" xml:lang=\"en\">\n"
  "<head><title>Test</title><base href=\"http://example.org/doc\"/>\n"
  "<link rel=\"next\" href=\"http://example.org/next\"/>\n"
  "<meta property=\"dc:creator\" content=\"Alice\"/></head>\n"
  "<body>\n"
  "<div about=\"#me\" typeof=\"foaf:Person\">\n"
  " <span property=\"foaf:name\">Alice <b>B</b> &amp; co</span>\n"
  " <span property=\"dc:date\" datatype=\"xsd:date\">2026-01-01</span>\n"
  " <a rel=\"foaf:knows\" href=\"http://example.org/bob\">Bob</a>\n"
  " <a rev=\"foaf:maker\" resource=\"[_:doc]\">doc</a>\n"
  " <div rel=\"foaf:knows\">\n"
  "  <span about=\"#carol\" property=\"foaf:name\" xml:lang=\"fr\">Carol</span>\n"
  "  <span typeof=\"foaf:Person\"/>\n"
  " </div>\n"
  "</div>\n"
  "</body></html>\n";

#define RDFA10_STATEMENTS 11

static int
check_rdfa10(void* data, int count)
{
  return count != RDFA10_STATEMENTS;
}

static int
test_rdfa10_sweep(raptor_world* world)
{
  static const parser_sweep extra = { -1, NULL, NULL, 0, check_rdfa10 };
  return sweep_parser(world, "rdfa", rdfa10_doc, &extra);
}


/* RDFa 1.1 in HTML: a vocabulary and a prefix, lists, an HTML and an XML
 * literal, a value from the time element, and a URI with dot segments.
 * Every term resolves, so that the parser has no warning to make: the
 * message of one is an allocation that the parse does not depend on. */
static const unsigned char rdfa11_doc[] =
  "<html xmlns=\"" XHTML "\" lang=\"en\"\n"
  " prefix=\"ex: http://example.org/ns# xsd: http://www.w3.org/2001/XMLSchema#\">\n"
  "<head><title>Test</title></head>\n"
  "<body vocab=\"http://example.org/vocab#\">\n"
  "<div about=\"/s\" typeof=\"Thing\">\n"
  " <span property=\"name\">Name</span>\n"
  " <span property=\"ex:made\" datatype=\"xsd:gYear\" content=\"2026\"/>\n"
  " <time property=\"ex:when\" datetime=\"2026-01-01\">New year</time>\n"
  " <ul>\n"
  "  <li property=\"ex:items\" inlist=\"\">one</li>\n"
  "  <li rel=\"ex:items\" inlist=\"\" href=\"http://example.org/two\">two</li>\n"
  "  <li property=\"ex:items\" inlist=\"\" resource=\"/three\"/>\n"
  " </ul>\n"
  " <div rel=\"ex:knows\" inlist=\"\"><span about=\"/a\"/><span about=\"/b\"/></div>\n"
  " <div rel=\"ex:related\"><span about=\"/c\"/><span typeof=\"ex:T\"/></div>\n"
  " <div property=\"ex:html\" datatype=\"rdf:HTML\">a <em class=\"x\">b</em>"
  " &amp; c<!-- note --></div>\n"
  " <div property=\"ex:xml\" datatype=\"rdf:XMLLiteral\">x <i>y</i></div>\n"
  " <a rev=\"ex:of\" href=\"/../a/b/../up/./x?q#f\">up</a>\n"
  "</div>\n"
  "</body></html>\n";

static int
check_rdfa11(void* data, int count)
{
  return count != 24;
}

static int
test_rdfa11_sweep(raptor_world* world)
{
  static const parser_sweep extra = { -1, NULL, NULL, 0, check_rdfa11 };
  return sweep_parser(world, "rdfa11", rdfa11_doc, &extra);
}


#ifdef RAPTOR_PARSER_RDFXML
/* RDF/XML in the metadata of SVG is parsed by a parser of its own, whose
 * statements join those of the RDFa around it. */
static const unsigned char embedded_doc[] =
  "<html xmlns=\"" XHTML "\" xmlns:ex=\"http://example.org/ns#\">\n"
  "<head><title>Test</title></head>\n"
  "<body about=\"http://example.org/s\">\n"
  "<span property=\"ex:before\">b</span>\n"
  "<svg xmlns=\"http://www.w3.org/2000/svg\"><metadata>\n"
  "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"\n"
  " xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
  "<rdf:Description rdf:about=\"http://example.org/pic\">\n"
  " <dc:title>Picture</dc:title>\n"
  " <dc:creator><rdf:Description><dc:title>Anon</dc:title></rdf:Description>"
  "</dc:creator>\n"
  "</rdf:Description>\n"
  "</rdf:RDF></metadata></svg>\n"
  "<span property=\"ex:after\">a</span>\n"
  "</body></html>\n";

static int
check_embedded(void* data, int count)
{
  return count != 5;
}

static int
test_embedded_sweep(raptor_world* world)
{
  static const parser_sweep extra = { -1, NULL, NULL, 0, check_embedded };
  return sweep_parser(world, "rdfa", embedded_doc, &extra);
}
#endif


/* The statements and graph marks of a parse */
struct rdfa_counts {
  int statements;
  int starts;
  int ends;
};

static void
count_rdfa_statement(void* data, raptor_statement* statement)
{
  ((struct rdfa_counts*)data)->statements++;
}

static void
count_rdfa_marks(void* data, raptor_uri* graph, int flags)
{
  struct rdfa_counts* counts = (struct rdfa_counts*)data;
  if(flags & RAPTOR_GRAPH_MARK_START)
    counts->starts++;
  else
    counts->ends++;
}

/* Fail each allocation of a document that is sent as one final chunk,
 * then use the parser again.  The chunk that fails must end the graph if
 * it started one, which it does before it makes the first statement.
 * The contexts of the elements that it left open must not turn up in
 * the next document, which has every statement. */
static int
test_reuse(raptor_world* world)
{
  static const unsigned char next[] =
    "<html xmlns=\"" XHTML "\"><head><title>Next</title></head>\n"
    "<body about=\"http://example.org/n\">"
    "<span property=\"http://example.org/p\">v</span>"
    "<a rel=\"http://example.org/q\" href=\"http://example.org/o\">o</a>"
    "</body></html>\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = !base;
  int index;

  for(index = 1; !failed; index++) {
    struct rdfa_counts counts = { 0, 0, 0 };
    raptor_parser* parser = raptor_new_parser(world, "rdfa");
    int rc = 0;
    int was_injected;

    if(!parser) {
      failed = 1;
      break;
    }
    raptor_parser_set_statement_handler(parser, &counts, count_rdfa_statement);
    raptor_parser_set_graph_mark_handler(parser, &counts, count_rdfa_marks);
    logs = injected = 0;
    remaining = index;
    rc = raptor_parser_parse_start(parser, base);
    if(!rc)
      rc = raptor_parser_parse_chunk(parser, rdfa10_doc,
                                     sizeof(rdfa10_doc) - 1, 1);
    remaining = 0;
    was_injected = injected;
    failed = !!rc != injected || logs || counts.starts != counts.ends ||
             counts.starts > 1 || counts.starts < !!counts.statements ||
             (injected ? counts.statements > RDFA10_STATEMENTS :
                         counts.statements != RDFA10_STATEMENTS);
    if(failed)
      fprintf(stderr, "rdfa chunk allocation %d rc %d logs %d "
              "statements %d starts %d ends %d\n", index, rc, logs,
              counts.statements, counts.starts, counts.ends);
    else {
      counts.statements = counts.starts = counts.ends = 0;
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, next, sizeof(next) - 1, 1) ||
               logs || counts.statements != 2 || counts.starts != 1 ||
               counts.ends != 1;
      if(failed)
        fprintf(stderr, "rdfa reuse after allocation %d logs %d statements %d "
                "starts %d ends %d\n", index, logs, counts.statements,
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


/* A document that is cut short is still diagnosed, once, and a failed
 * allocation is not reported as an error in the document.  The document
 * has a statement before the cut, so that the allocations of a statement
 * are among those that fail. */
static int
test_truncated(raptor_world* world)
{
  return check_truncated_parse(world, "rdfa", (const unsigned char*)
    "<html xmlns=\"" XHTML "\"><head><title>Cut</title></head>\n"
    "<body about=\"http://example.org/s\">"
    "<span property=\"http://example.org/q\">whole</span>"
    "<span property=\"http://example.org/p\">value");
}


/* A name with a prefix that the document does not declare is an error in
 * the document: it is reported, and the parse carries on to the
 * statements after it.  When an allocation fails as well the parse
 * fails, and reports nothing more than that error. */
static int
test_undeclared_prefix(raptor_world* world)
{
  static const unsigned char doc[] =
    "<html xmlns=\"" XHTML "\"><head><title>Prefix</title></head>\n"
    "<body about=\"http://example.org/s\">"
    "<x:y property=\"http://example.org/p\">v</x:y>"
    "<span property=\"http://example.org/q\">w</span>"
    "</body></html>\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int expected_logs = 0;
  int failed = !base;
  int index;

  /* The first pass, at index 0, has no failure */
  for(index = 0; !failed; index++) {
    int count = 0;
    raptor_parser* parser = raptor_new_parser(world, "rdfa");
    int rc = 1;

    if(!parser) {
      failed = 1;
      break;
    }
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    logs = injected = late_logs = 0;
    log_text[0] = '\0';
    if(!raptor_parser_parse_start(parser, base)) {
      remaining = index;
      rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
      remaining = 0;
    }
    raptor_free_parser(parser);
    if(!index) {
      failed = rc || !logs || count != 2 ||
               !strstr(log_text, "Undeclared XML prefix");
      expected_logs = logs;
    } else if(injected)
      failed = !rc || logs > expected_logs || count > 2;
    else
      failed = rc || logs != expected_logs || count != 2;
    if(failed)
      fprintf(stderr, "rdfa prefix allocation %d rc %d logs %d statements %d "
              "text %s\n", index, rc, logs, count, log_text);
    if(index && !injected)
      break;
  }
  if(base)
    raptor_free_uri(base);
  return failed || index < 2;
}


const fault_test tests_rdfa[] = {
  { "rdfa10-sweep", test_rdfa10_sweep },
  { "rdfa11-sweep", test_rdfa11_sweep },
#ifdef RAPTOR_PARSER_RDFXML
  { "embedded-sweep", test_embedded_sweep },
#endif
  { "reuse", test_reuse },
  { "truncated", test_truncated },
  { "undeclared-prefix", test_undeclared_prefix },
  TEST_END
};

#else

/* A build without the RDFa parser has none of these tests */
const fault_test tests_rdfa[] = { TEST_END };

#endif
