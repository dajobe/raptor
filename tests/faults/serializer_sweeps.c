/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * serializer_sweeps.c - Serializer checks shared by the fault injection tests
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
      armed.format = 1;
      failed = !add_graph(world, ser, base, first) || !injected || logs;
      armed.format = 0;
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
        armed.format = 1;
        failed = !raptor_serializer_serialize_end(ser);
        armed.format = 0;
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
