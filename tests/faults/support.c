/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * support.c - Handlers and input shared by the fault injection tests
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

static int statement_failed; /* Saved by the void statement callbacks */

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

static void
free_graph_statement(void* data)
{
  raptor_free_statement((raptor_statement*)data);
}

/* The same statements kept for later, so that a sweep of a serializer
 * counts the serializer's allocations and not those of the Turtle parser. */
raptor_sequence*
load_graph(raptor_world* world, raptor_uri* base, const unsigned char* doc)
{
  raptor_sequence* graph;
  graph = raptor_new_sequence(free_graph_statement, NULL);
  if(graph && parse_graph(world, base, doc, graph, store_statement)) {
    raptor_free_sequence(graph);
    graph = NULL;
  }
  return graph;
}
