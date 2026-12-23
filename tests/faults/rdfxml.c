/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * rdfxml.c - Fault injection tests of the RDF/XML parser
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

/* These tests need the RDF/XML parser.  A build without it has the
 * empty table at the end of this file. */
#ifdef RAPTOR_PARSER_RDFXML


/* The values outside ASCII are there for the check that they are in
 * Unicode Normal Form C, which needs working memory in some builds. */
static const unsigned char rdfxml_doc[] =
  "<?xml version='1.0'?>\n"
  "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'\n"
  "  xmlns:ex='http://example.org/ns#' xml:base='http://example.org/base/' xml:lang='en'>\n"
  "<rdf:Description rdf:about='s' ex:attr='v' ex:accent='caf\xc3\xa9' "
  "rdf:value='na\xc3\xaf" "ve'>\n"
  " <ex:n>\xc3\xa9t\xc3\xa9</ex:n>\n"
  " <ex:x rdf:parseType='Literal'><b xmlns='urn:x:'>\xc3\xa9</b></ex:x>\n"
  " <ex:p rdf:parseType='Literal'><b xmlns='urn:x:' a='1'>text</b></ex:p>\n"
  " <ex:q rdf:parseType='Resource'><ex:r rdf:datatype='http://example.org/dt'>1</ex:r></ex:q>\n"
  " <ex:c rdf:parseType='Collection'><rdf:Description rdf:about='a'/><ex:T rdf:nodeID='n1'/></ex:c>\n"
  " <ex:id rdf:ID='stmt1' xml:lang='fr'>bonjour</ex:id>\n"
  " <ex:res rdf:resource='other' xml:base='sub/'/>\n"
  " <ex:bag><rdf:Bag><rdf:li>one</rdf:li><rdf:li rdf:resource='two'/></rdf:Bag></ex:bag>\n"
  "</rdf:Description>\n"
  "</rdf:RDF>\n";

static int
test_sweep(raptor_world* world)
{
  return sweep_parser(world, "rdfxml", rdfxml_doc, NULL);
}


/* The bag's type, and for each of the two properties the statement, its
 * bag membership and four reification statements. */
static int
check_bag(void* data, int count)
{
  return count != 13;
}

/* Parsed with rdf:bagID enabled, so that each statement in the node is
 * also recorded in the bag and reified. */
static int
test_bagid(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'\n"
    "  xmlns:ex='http://example.org/ns#'>\n"
    "<rdf:Description rdf:about='http://example.org/s' rdf:bagID='bag'>\n"
    " <ex:p>one</ex:p>\n"
    " <ex:q rdf:ID='stmt'>two</ex:q>\n"
    "</rdf:Description>\n"
    "</rdf:RDF>\n";
  static const parser_sweep extra = {
    RAPTOR_OPTION_ALLOW_BAGID, NULL, NULL, 0, check_bag
  };

  return sweep_parser(world, "rdfxml", doc, &extra);
}


/* An rdf:bagID that is not a name is an error in the document: it is
 * reported, the node is passed over and the parse does not fail.  The
 * term of the bag is made before the name is looked at, and when it
 * cannot be the parse must fail all the same.  A pass that returns
 * success after a failed allocation can only be one that lost the
 * message of the error, which the library then writes to stderr. */
static int
test_bad_bagid(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'\n"
    "  xmlns:ex='http://example.org/ns#'>\n"
    "<rdf:Description rdf:about='http://example.org/s' rdf:bagID='1bad'>\n"
    " <ex:p>one</ex:p>\n"
    "</rdf:Description>\n"
    "</rdf:RDF>\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int index;
  int failed = !base;

  for(index = 1; !failed; index++) {
    raptor_parser* parser = raptor_new_parser(world, "rdfxml");
    int rc;

    if(!parser) {
      failed = 1;
      break;
    }
    raptor_parser_set_option(parser, RAPTOR_OPTION_ALLOW_BAGID, NULL, 1);
    logs = injected = 0;
    rc = raptor_parser_parse_start(parser, base);
    if(!rc) {
      remaining = index;
      rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
      remaining = 0;
    }
    raptor_free_parser(parser);
    if(rc ? !injected : (injected ? logs != 0 : logs != 1)) {
      fprintf(stderr, "Bad rdf:bagID allocation %d failed (rc %d, injected "
              "%d, logs %d)\n", index, rc, injected, logs);
      failed = 1;
    }
    if(!injected)
      break;
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* An empty rdf:ID is an error in the document that ends the parse.  It
 * must be reported as one: nothing else tells the application why the
 * parse failed, and no allocation did. */
static int
test_empty_id(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'\n"
    "  xmlns:ex='http://example.org/ns#'>\n"
    "<rdf:Description rdf:about='http://example.org/s'>\n"
    " <ex:q rdf:ID=''>two</ex:q>\n"
    "</rdf:Description>\n"
    "</rdf:RDF>\n";
  raptor_parser* parser = raptor_new_parser(world, "rdfxml");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int rc = 0;
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    logs = injected = 0;
    log_text[0] = '\0';
    rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
    failed = !rc || injected || logs != 1 || !strstr(log_text, "rdf:ID");
    if(failed)
      fprintf(stderr, "Empty rdf:ID failed (rc %d, logs %d, last %s)\n", rc,
              logs, log_text);
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


static int
test_literal_writer(raptor_world* world)
{
  return check_writer_parser(world, "rdfxml", (const unsigned char*)
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<rdf:Description rdf:about='s'><p xmlns='urn:t:' rdf:parseType='Literal'>"
    "<b>text</b></p></rdf:Description></rdf:RDF>");
}


/* Restart while the first document still owns an XML literal writer. */
static int
test_restart(raptor_world* world)
{
  static const unsigned char partial[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<rdf:Description rdf:about='s'><p xmlns='urn:t:' rdf:parseType='Literal'>"
    "<b>unfinished";
  static const unsigned char valid[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<rdf:Description rdf:about='s'><p xmlns='urn:t:'>ok</p>"
    "</rdf:Description></rdf:RDF>";
  raptor_parser* parser = raptor_new_parser(world, "rdfxml");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int count = 0;
  int failed = 1;

  if(parser && base) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    if(!raptor_parser_parse_start(parser, base) &&
       raptor_parser_parse_chunk(parser, partial, sizeof(partial) - 1, 1)) {
      logs = count = 0;
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, valid, sizeof(valid) - 1, 1) ||
               count != 1 || logs;
    }
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Input that stops inside a property element */
/* A property attribute named by a prefix alone has no URI.  That is in
 * the document and no failure: the attribute makes no statement and the
 * one after it makes its own. */
static int
test_prefix_attribute(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'"
    " xmlns:ex='http://example.org/ns#'>"
    "<rdf:Description rdf:about='http://example.org/s' ex:='v' ex:p='w'/>"
    "</rdf:RDF>";
  raptor_parser* parser = raptor_new_parser(world, "rdfxml");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int count = 0;
  int failed = 1;

  if(parser && base) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    injected = 0;
    failed = raptor_parser_parse_start(parser, base) ||
             raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
             count != 1 || injected;
    if(failed)
      fprintf(stderr, "Prefix attribute failed (statements %d)\n", count);
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


static int
test_truncated(raptor_world* world)
{
  return check_truncated_parse(world, "rdfxml", (const unsigned char*)
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<rdf:Description rdf:about='s' xml:lang='en'>"
    "<p xmlns='urn:t:' rdf:ID='r'>text</p><q xmlns='urn:t:'>unfinished");
}

/* Input that stops inside content that is copied through an XML writer,
 * where a lost write must fail the parse there and then. */
static int
test_truncated_literal(raptor_world* world)
{
  return check_truncated_parse(world, "rdfxml", (const unsigned char*)
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<rdf:Description rdf:about='s'>"
    "<p xmlns='urn:t:' rdf:parseType='Literal'>some <b a='1'>bold</b> text"
    "<!-- comment --> and <i>unfinished");
}


/* RDF/XML embedded in SVG metadata is read by a child parser that takes
 * its events from the host's SAX2.  When the child fails it is the host's
 * XML parser that has to stop, before it reports the input as cut short.
 * The pass without a failure checks that it is otherwise reported. */
static int
test_embedded(raptor_world* world)
{
  static const unsigned char doc[] =
    "<svg xmlns='http://www.w3.org/2000/svg'><metadata>"
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<rdf:Description rdf:about='http://example.org/s'>"
    "<p xmlns='urn:t:' rdf:parseType='Literal'><b>unfinished";
  raptor_uri* base;
  int pass;
  int failed = 0;

  if(!raptor_world_is_parser_name(world, "rdfa"))
    return 0;
  base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  for(pass = 0; pass < 2 && !failed; pass++) {
    raptor_parser* parser = raptor_new_parser(world, "rdfa");
    int rc;

    logs = injected = 0;
    if(!parser || !base || raptor_parser_parse_start(parser, base))
      failed = 1;
    else {
      /* The literal's XML writer needs a namespace stack of its own */
      armed.namespaces = !pass;
      rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
      armed.namespaces = 0;
      failed = !rc || (pass ? (injected || !logs) : (!injected || logs));
    }
    if(parser)
      raptor_free_parser(parser);
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Count the errors like count_logs() and note the ones about the length
 * of a language tag */
static void
count_language_logs(void* data, raptor_log_message* message)
{
  int* language = (int*)data;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR && message->text &&
     strstr(message->text, "Language tag exceeds"))
    (*language)++;
  count_logs(NULL, message);
}

/* A term cannot hold a language tag of more than 255 bytes.  That is a
 * fault in the input and not a failed allocation, so the parse fails
 * with a diagnostic that says so and delivers no statement for the
 * literal. */
static int
test_long_language(raptor_world* world)
{
  static const char head[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'"
    " xmlns:ex='http://example.org/ns#'>"
    "<rdf:Description rdf:about='http://example.org/s' xml:lang='en";
  static const char tail[] =
    "'><ex:p>text</ex:p></rdf:Description></rdf:RDF>";
  enum { subtags = 32 };
  static char doc[sizeof(head) + subtags * 9 + sizeof(tail)];
  int count = 0;
  int language = 0;
  raptor_parser* parser = raptor_new_parser(world, "rdfxml");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 1;
  int i;

  strcpy(doc, head);
  for(i = 0; i < subtags; i++)
    strcat(doc, "-abcdefgh");
  strcat(doc, tail);
  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    raptor_world_set_log_handler(world, &language, count_language_logs);
    logs = injected = 0;
    failed = !raptor_parser_parse_chunk(parser, (const unsigned char*)doc,
                                        strlen(doc), 1) ||
             logs != 1 || language != 1 || count || injected;
    raptor_world_set_log_handler(world, NULL, count_logs);
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The graph marks of a parse.  A parser gives its statement handler and
 * its graph mark handler the same data, so the statements go here too. */
struct graph_marks {
  int statements;
  int starts;
  int ends;
};

static void
count_graph_marks(void* data, raptor_uri* graph, int flags)
{
  struct graph_marks* marks = (struct graph_marks*)data;
  if(flags & RAPTOR_GRAPH_MARK_START)
    marks->starts++;
  else
    marks->ends++;
}

static void
count_graph_statement(void* data, raptor_statement* statement)
{
  ((struct graph_marks*)data)->statements++;
}

/* The same, for a handler that is given the parser to abort at the end
 * of a graph */
struct aborted_marks {
  struct graph_marks marks;
  raptor_parser* parser;
};

static void
abort_at_graph_end(void* data, raptor_uri* graph, int flags)
{
  struct aborted_marks* aborted = (struct aborted_marks*)data;
  count_graph_marks(&aborted->marks, graph, flags);
  if(!(flags & RAPTOR_GRAPH_MARK_START))
    raptor_parser_parse_abort(aborted->parser);
}

/* A parse that fails after it delivered a statement has opened the
 * default graph and must end it in the chunk that fails, since the
 * chunks after that one are not looked at.  The XML parser reads the
 * first chunk when it is given the second, so that is the call whose
 * allocations fail here, each in turn.  Some of them must come after the
 * first statement, or this did not test what it is for.
 *
 * The handler of the end mark is the last thing a parse calls.  If it
 * aborts the parse, the chunk that was otherwise complete must say so.
 *
 * An application can also abort a parse between two chunks.  No chunk
 * has failed then, so the graph is still open, and the next chunk, which
 * fails without reading its input, ends it. */
static int
test_graph_marks(raptor_world* world)
{
  static const unsigned char first[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'"
    " xmlns:ex='http://example.org/ns#'>"
    "<rdf:Description rdf:about='http://example.org/s'>"
    "<ex:p>one</ex:p><ex:p>two</ex:p><ex:p>three</ex:p>";
  static const unsigned char second[] = "<ex:p>four</ex:p>";
  static const unsigned char last[] = "</rdf:Description></rdf:RDF>";
  struct graph_marks marks = { 0, 0, 0 };
  raptor_parser* parser = raptor_new_parser(world, "rdfxml");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int opened = 0;
  int failed = 1;
  int index;

  if(parser) {
    raptor_parser_set_statement_handler(parser, &marks, count_graph_statement);
    raptor_parser_set_graph_mark_handler(parser, &marks, count_graph_marks);
  }
  for(index = 1; parser && base; index++) {
    int rc;
    marks.statements = marks.starts = marks.ends = 0;
    logs = injected = 0;
    if(raptor_parser_parse_start(parser, base) ||
       raptor_parser_parse_chunk(parser, first, sizeof(first) - 1, 0))
      break;
    remaining = index;
    rc = raptor_parser_parse_chunk(parser, second, sizeof(second) - 1, 0);
    remaining = 0;
    if(logs || !!rc != injected)
      break;
    if(!injected) {
      failed = raptor_parser_parse_chunk(parser, last, sizeof(last) - 1, 1) ||
               marks.starts != 1 || marks.ends != 1 ||
               marks.statements != 4 || !opened || logs;
      break;
    }
    if(marks.starts)
      opened++;
    if(marks.starts != marks.ends ||
       !raptor_parser_parse_chunk(parser, last, sizeof(last) - 1, 1) ||
       marks.starts != marks.ends || logs)
      break;
  }
  if(failed)
    fprintf(stderr, "Graph marks at allocation %d: %d starts, %d ends, "
            "%d passes failed in an open graph\n",
            index, marks.starts, marks.ends, opened);
  if(!failed) {
    struct aborted_marks aborted = { { 0, 0, 0 }, NULL };
    aborted.parser = parser;
    raptor_parser_set_statement_handler(parser, &aborted, count_graph_statement);
    raptor_parser_set_graph_mark_handler(parser, &aborted, abort_at_graph_end);
    logs = injected = 0;
    failed = raptor_parser_parse_start(parser, base) ||
             raptor_parser_parse_chunk(parser, first, sizeof(first) - 1, 0) ||
             !raptor_parser_parse_chunk(parser, last, sizeof(last) - 1, 1) ||
             aborted.marks.starts != 1 || aborted.marks.ends != 1 ||
             aborted.marks.statements != 3 || logs;
    if(failed)
      fprintf(stderr, "Abort at the end of a graph was not reported\n");
  }
  if(!failed) {
    marks.statements = marks.starts = marks.ends = 0;
    raptor_parser_set_statement_handler(parser, &marks, count_graph_statement);
    raptor_parser_set_graph_mark_handler(parser, &marks, count_graph_marks);
    logs = injected = 0;
    failed = raptor_parser_parse_start(parser, base) ||
             raptor_parser_parse_chunk(parser, first, sizeof(first) - 1, 0) ||
             raptor_parser_parse_chunk(parser, second, sizeof(second) - 1, 0) ||
             marks.starts != 1 || marks.ends;
    if(!failed) {
      int statements = marks.statements;
      raptor_parser_parse_abort(parser);
      failed = !raptor_parser_parse_chunk(parser, last, sizeof(last) - 1, 1) ||
               marks.starts != 1 || marks.ends != 1 ||
               marks.statements != statements || logs;
    }
    if(failed)
      fprintf(stderr, "Abort between chunks: %d starts, %d ends, "
              "%d statements, logs %d\n", marks.starts, marks.ends,
              marks.statements, logs);
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


const fault_test tests_rdfxml[] = {
  { "sweep", test_sweep },
  { "bagid", test_bagid },
  { "bad-bagid", test_bad_bagid },
  { "empty-id", test_empty_id },
  { "literal-writer", test_literal_writer },
  { "restart", test_restart },
  { "prefix-attribute", test_prefix_attribute },
  { "truncated", test_truncated },
  { "truncated-literal", test_truncated_literal },
  { "embedded", test_embedded },
  { "long-language", test_long_language },
  { "graph-marks", test_graph_marks },
  TEST_END
};

#else

/* A build without the RDF/XML parser has none of these tests */
const fault_test tests_rdfxml[] = { TEST_END };

#endif
