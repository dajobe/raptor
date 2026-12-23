/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * rss_serializer.c - Fault injection tests of the RSS 1.0 and Atom serializers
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

/* These tests need the RSS 1.0 and Atom serializers, the Turtle parser
 * that loads their graph, and the RDF/XML and the RSS and Atom parsers
 * that read their output back.  A build without one of them has the
 * empty table at the end of this file. */
#if defined(RAPTOR_SERIALIZER_RSS_1_0) && \
    defined(RAPTOR_SERIALIZER_ATOM) && \
    defined(RAPTOR_PARSER_TURTLE) && defined(RAPTOR_PARSER_RDFXML) && \
    defined(RAPTOR_PARSER_RSS)

#include <libxml/parser.h>
#include <libxml/tree.h>


static int
test_rss(raptor_world* world)
{
  return sweep_serializer(world, "rss-1.0", NULL);
}

static int
test_rss_triples(raptor_world* world)
{
  return sweep_serializer(world, "rss-1.0", "rdf-xml");
}

static int
test_atom(raptor_world* world)
{
  return sweep_serializer(world, "atom", NULL);
}

static int
test_atom_triples(raptor_world* world)
{
  return sweep_serializer(world, "atom", "atom-triples");
}

/* The comparison that atom-triples relies on tells the owners of the
 * embedded blocks apart */
static int
test_embedded_digest(raptor_world* world)
{
  return check_embedded_digest(world);
}

static int
test_rss_namespaces(raptor_world* world)
{
  return check_namespaces(world, "rss-1.0");
}

static int
test_atom_namespaces(raptor_world* world)
{
  return check_namespaces(world, "atom");
}


/* Write the shared graph as an Atom feed to a string, with the entry URI
 * option set to @entry unless that is NULL */
static int
write_atom(raptor_world* world, raptor_uri* base, const char* entry,
           void** output, size_t* length)
{
  raptor_serializer* ser = raptor_new_serializer(world, "atom");
  int failed = 1;

  if(ser)
    failed = (entry &&
              raptor_serializer_set_option(ser, RAPTOR_OPTION_ATOM_ENTRY_URI,
                                           entry, 0)) ||
             raptor_serializer_start_to_string(ser, base, output, length) ||
             add_graph(world, ser, base, turtle_doc) ||
             raptor_serializer_serialize_end(ser) || !*output;
  if(ser)
    raptor_free_serializer(ser);
  return failed;
}

/* Whether the document element of @doc is an Atom entry with one Atom
 * id of its own, which is @id */
static int
is_atom_entry(const char* doc, size_t length, const char* id)
{
  static const xmlChar atom[] = "http://www.w3.org/2005/Atom";
  xmlDocPtr xml = xmlReadMemory(doc, (int)length, "entry.xml", NULL,
                                XML_PARSE_NONET);
  xmlNodePtr root = xml ? xmlDocGetRootElement(xml) : NULL;
  xmlNodePtr node;
  int ids = 0;
  int found = 0;

  if(root && root->ns && xmlStrEqual(root->ns->href, atom) &&
     xmlStrEqual(root->name, (const xmlChar*)"entry")) {
    for(node = root->children; node; node = node->next) {
      xmlChar* content;
      if(node->type != XML_ELEMENT_NODE || !node->ns ||
         !xmlStrEqual(node->ns->href, atom) ||
         !xmlStrEqual(node->name, (const xmlChar*)"id"))
        continue;
      ids++;
      content = xmlNodeGetContent(node);
      if(content) {
        found += !strcmp((const char*)content, id);
        xmlFree(content);
      }
    }
  }
  if(xml)
    xmlFreeDoc(xml);
  return ids == 1 && found == 1;
}

/* The entry URI option picks one entry to write in place of the feed.
 * An empty string is no URI and picks none, like a URI that matches no
 * entry: the whole feed is written, as it is without the option.  It is
 * not a failed allocation of the URI, which is what an entry URI that
 * cannot be made otherwise means. */
static int
test_atom_entry(raptor_world* world)
{
  static const char* const entries[4] = {
    NULL, "", "http://example.org/none", "http://example.org/item1"
  };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  void* output[4] = { NULL, NULL, NULL, NULL };
  size_t length[4] = { 0, 0, 0, 0 };
  int failed = !base;
  int i;

  logs = injected = 0;
  for(i = 0; i < 4 && !failed; i++)
    failed = write_atom(world, base, entries[i], &output[i], &length[i]) || logs;
  if(!failed)
    failed = length[1] != length[0] || memcmp(output[1], output[0], length[0]) ||
             length[2] != length[0] || memcmp(output[2], output[0], length[0]) ||
             is_atom_entry((const char*)output[0], length[0], entries[3]) ||
             !is_atom_entry((const char*)output[3], length[3], entries[3]);
  if(failed)
    fprintf(stderr, "Atom entry URI option %d failed (logs %d)\n", i, logs);
  /* The end of the document makes a URI of the option.  Fail each of its
   * allocations in turn, that one among them: an entry URI that could not
   * be made must fail the document and not be taken for one that matches
   * no entry, which writes the feed.  A failed end stores no string. */
  for(i = 1; !failed; i++) {
    raptor_serializer* ser = raptor_new_serializer(world, "atom");
    void* document = NULL;
    size_t size = 0;
    int rc = 0;

    if(!ser ||
       raptor_serializer_set_option(ser, RAPTOR_OPTION_ATOM_ENTRY_URI,
                                    "http://example.org/an-entry-of-no-feed", 0) ||
       raptor_serializer_start_to_string(ser, base, &document, &size) ||
       add_graph(world, ser, base, turtle_doc))
      failed = 1;
    else {
      logs = injected = 0;
      remaining = i;
      rc = raptor_serializer_serialize_end(ser);
      remaining = 0;
      failed = !!rc != injected || logs || (rc && document) ||
               (!rc && !document);
    }
    if(failed)
      fprintf(stderr, "Atom entry URI failed at allocation %d of the end "
              "(rc %d, injected %d, logs %d, document %s)\n", i, rc,
              injected, logs, document ? "stored" : "not stored");
    if(ser)
      raptor_free_serializer(ser);
    if(document)
      raptor_free_memory(document);
    if(!injected)
      break;
  }
  for(i = 0; i < 4; i++) {
    if(output[i])
      raptor_free_memory(output[i]);
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The serializer keeps the subject of the rdf:Seq that lists the items.
 * A graph can have more than one, and the last one is used: the items of
 * this feed are in the second.  The subject of the first must be
 * released when it is replaced, which shows as a lost block under a
 * memory checker only. */
/* A channel that is a blank node has no URI for the link that a feed
 * gives to itself, nor for its identifier.  That is in the triples and
 * is no failure: a feed is written, with a link that has no address. */
static int
test_blank_channel(raptor_world* world)
{
  static const unsigned char doc[] =
    "@prefix rss: <http://purl.org/rss/1.0/> .\n"
    "[] a rss:channel ; rss:title \"T\" ; rss:link \"http://example.org/\" ;\n"
    "  rss:description \"D\" .\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_serializer* ser = raptor_new_serializer(world, "atom");
  void* document = NULL;
  size_t length = 0;
  int failed = 1;

  if(base && ser) {
    logs = injected = 0;
    failed = raptor_serializer_start_to_string(ser, base, &document, &length) ||
             add_graph(world, ser, base, doc) ||
             raptor_serializer_serialize_end(ser) || logs || injected ||
             !document ||
             !strstr((const char*)document, "<link href=\"\"") ||
             !strstr((const char*)document, "</feed>");
  }
  if(failed)
    fprintf(stderr, "Atom feed of a blank node channel failed (logs %d, "
            "document %s)\n", logs, document ? (const char*)document : "NULL");
  if(ser)
    raptor_free_serializer(ser);
  if(document)
    raptor_free_memory(document);
  if(base)
    raptor_free_uri(base);
  return failed;
}


static int
test_sequences(raptor_world* world)
{
  static const unsigned char doc[] =
    "@prefix rdf: <http://www.w3.org/1999/02/22-rdf-syntax-ns#> .\n"
    "@prefix rss: <http://purl.org/rss/1.0/> .\n"
    "<http://example.org/feed> a rss:channel ; rss:title \"Feed\" ;\n"
    "  rss:link <http://example.org/> ; rss:description \"desc\" ;\n"
    "  rss:items _:items .\n"
    "_:other a rdf:Seq .\n"
    "_:items a rdf:Seq ; rdf:_1 <http://example.org/item1> .\n"
    "<http://example.org/item1> a rss:item ; rss:title \"Item\" ;\n"
    "  rss:link <http://example.org/item1> .\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_serializer* ser = raptor_new_serializer(world, "rss-1.0");
  void* document = NULL;
  size_t size = 0;
  int failed = 1;

  logs = 0;
  if(base && ser &&
     !raptor_serializer_start_to_string(ser, base, &document, &size) &&
     !add_graph(world, ser, base, doc) &&
     !raptor_serializer_serialize_end(ser))
    failed = logs || !document ||
             !strstr((const char*)document,
                     "<rdf:li rdf:resource=\"item1\"/>");
  if(failed)
    fprintf(stderr, "Feed with two sequences is %s\n",
            document ? (const char*)document : "not stored");
  if(ser)
    raptor_free_serializer(ser);
  if(document)
    raptor_free_memory(document);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* RSS buffers statements until serialize_end().  Wait until the channel
 * is complete before failing namespace formatting in the XML writer. */
static int
test_writer(raptor_world* world)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/s");
  raptor_serializer* ser = raptor_new_serializer(world, "rss-1.0");
  raptor_iostream* io = raptor_new_iostream_to_sink(world);
  int failed = 1;

  logs = injected = 0;
  if(base && ser && io && !raptor_serializer_start_to_iostream(ser, base, io) &&
     !add_graph(world, ser, base, (const unsigned char*)
       "<feed> a <http://purl.org/rss/1.0/channel> ; "
       "<http://purl.org/rss/1.0/title> \"Feed\" .")) {
    armed.format = 1;
    failed = !raptor_serializer_serialize_end(ser) || !injected || logs;
    armed.format = 0;
  }
  if(ser)
    raptor_free_serializer(ser);
  if(io)
    raptor_free_iostream(io);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The stream of a feed that writes a second feed, with a serializer of
 * its own, when the first one starts to arrive */
struct nested_feed {
  raptor_world* world;
  raptor_uri* base;
  const char* name;            /* Syntax of the second feed, until written */
  int failed;
  raptor_stringbuffer* text;   /* The first feed */
};

static int
nested_write_bytes(void* data, const void* ptr, size_t size, size_t nmemb)
{
  struct nested_feed* nested = (struct nested_feed*)data;

  if(nested->name) {
    raptor_serializer* ser = raptor_new_serializer(nested->world, nested->name);
    void* output = NULL;
    size_t length = 0;

    nested->name = NULL;
    if(!ser ||
       raptor_serializer_start_to_string(ser, nested->base, &output, &length) ||
       add_graph(nested->world, ser, nested->base, turtle_doc) ||
       raptor_serializer_serialize_end(ser) || !output || !length)
      nested->failed = 1;
    if(ser)
      raptor_free_serializer(ser);
    if(output)
      raptor_free_memory(output);
  }
  if(raptor_stringbuffer_append_counted_string(nested->text,
                                               (const unsigned char*)ptr,
                                               size * nmemb, 1))
    return -1;
  return (int)nmemb;
}

static int
nested_write_byte(void* data, const int byte)
{
  unsigned char c = (unsigned char)byte;
  return nested_write_bytes(data, &c, 1, 1) != 1;
}

/* Write the shared graph as a feed in syntax @name to a string or, if
 * @nested is given, to its stream.  Returns non-zero on failure. */
static int
write_feed(raptor_world* world, const char* name, raptor_uri* base,
           struct nested_feed* nested, void** output, size_t* length)
{
  static const raptor_iostream_handler handler = {
    2, NULL, NULL, nested_write_byte, nested_write_bytes, NULL, NULL, NULL
  };
  raptor_serializer* ser = raptor_new_serializer(world, name);
  raptor_iostream* io = NULL;
  int failed = 1;

  if(nested)
    io = raptor_new_iostream_from_handler(world, nested, &handler);
  if(ser && (io || !nested))
    failed = (nested ? raptor_serializer_start_to_iostream(ser, base, io) :
                       raptor_serializer_start_to_string(ser, base, output, length)) ||
             add_graph(world, ser, base, turtle_doc) ||
             raptor_serializer_serialize_end(ser);
  if(ser)
    raptor_free_serializer(ser);
  if(io)
    raptor_free_iostream(io);
  return failed;
}

/* Two feed serializers of one world each have the XML names of their own
 * document.  While one is writing its feed, another starts, writes all
 * of a feed and is destroyed: the first feed must come out as it does
 * alone.  The names used to be shared through the world, where the
 * second serializer replaced and then freed the ones in use. */
static int
check_nested_feeds(raptor_world* world, const char* outer, const char* inner)
{
  struct nested_feed nested;
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  void* expected = NULL;
  size_t length = 0;
  int failed = 1;

  nested.world = world;
  nested.base = base;
  nested.name = inner;
  nested.failed = 0;
  nested.text = raptor_new_stringbuffer();
  logs = injected = 0;
  if(base && nested.text &&
     !write_feed(world, outer, base, NULL, &expected, &length) && expected &&
     !write_feed(world, outer, base, &nested, NULL, NULL)) {
    const unsigned char* found = raptor_stringbuffer_as_string(nested.text);
    failed = nested.failed || nested.name || logs || !found ||
             raptor_stringbuffer_length(nested.text) != length ||
             memcmp(found, expected, length);
  }
  if(failed)
    fprintf(stderr, "%s feed written around a %s feed failed (logs %d)\n",
            outer, inner, logs);
  if(nested.text)
    raptor_free_stringbuffer(nested.text);
  if(expected)
    raptor_free_memory(expected);
  if(base)
    raptor_free_uri(base);
  return failed;
}

static int
test_nested(raptor_world* world)
{
  return check_nested_feeds(world, "rss-1.0", "atom") ||
         check_nested_feeds(world, "atom", "rss-1.0") ||
         check_nested_feeds(world, "rss-1.0", "rss-1.0");
}


/* The dates keep the Atom writer from filling in the current time, which
 * would differ between two documents that are compared. */
#define FEED(id, title) \
  "@prefix rss: <http://purl.org/rss/1.0/> .\n" \
  "@prefix dc: <http://purl.org/dc/elements/1.1/> .\n" \
  "<http://example.org/" id "> a rss:channel ; rss:title \"" title "\" ;\n" \
  "  rss:link <http://example.org/" id "> ; rss:description \"about " title "\" ;\n" \
  "  dc:date \"2026-01-01T00:00:00Z\" ;\n" \
  "  rss:items [ a <http://www.w3.org/1999/02/22-rdf-syntax-ns#Seq> ;\n" \
  "    <http://www.w3.org/1999/02/22-rdf-syntax-ns#_1> <http://example.org/" id "/1> ] .\n" \
  "<http://example.org/" id "/1> a rss:item ; rss:title \"" title " item\" ;\n" \
  "  rss:link <http://example.org/" id "/1> ; dc:date \"2026-01-02T00:00:00Z\" ;\n" \
  "  <http://example.org/ns#extra> \"" id "\" .\n"

static const unsigned char first_feed[] = FEED("old", "Old");
static const unsigned char second_feed[] = FEED("new", "New");

static int
test_rss_reuse(raptor_world* world)
{
  return check_serializer_reuse(world, "rss-1.0", first_feed, second_feed);
}

static int
test_atom_reuse(raptor_world* world)
{
  return check_serializer_reuse(world, "atom", first_feed, second_feed);
}


const fault_test tests_rss_serializer[] = {
  { "rss", test_rss },
  { "rss-triples", test_rss_triples },
  { "atom", test_atom },
  { "atom-triples", test_atom_triples },
  { "embedded-digest", test_embedded_digest },
  { "rss-namespaces", test_rss_namespaces },
  { "atom-namespaces", test_atom_namespaces },
  { "atom-entry", test_atom_entry },
  { "blank-channel", test_blank_channel },
  { "sequences", test_sequences },
  { "writer", test_writer },
  { "nested", test_nested },
  { "rss-reuse", test_rss_reuse },
  { "atom-reuse", test_atom_reuse },
  TEST_END
};

#else

/* A build without one of those formats has none of these tests */
const fault_test tests_rss_serializer[] = { TEST_END };

#endif
