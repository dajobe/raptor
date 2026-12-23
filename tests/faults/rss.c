/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * rss.c - Fault injection tests of the RSS and Atom parser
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

/* These tests need the RSS and Atom parser.  A build without it has
 * the empty table at the end of this file. */
#ifdef RAPTOR_PARSER_RSS


static int
test_rss1(raptor_world* world)
{
  return sweep_parser(world, "rss-tag-soup", (const unsigned char*)
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#' xmlns='http://purl.org/rss/1.0/'>"
    "<channel rdf:about='http://example.org/c'><title>T</title><link>http://example.org/</link>"
    "<description>D</description><items><rdf:Seq><rdf:li rdf:resource='http://example.org/i'/></rdf:Seq></items>"
    "</channel><item rdf:about='http://example.org/i'><title>I</title><link>http://example.org/i</link></item>"
    "</rdf:RDF>", NULL);
}


/* What was seen of the second item of the RSS 2.0 feed */
typedef struct {
  int later;
  int date;
} later_item;

static void
record_later(void* data, raptor_statement* statement)
{
  later_item* item = (later_item*)data;
  const char* predicate;
  const char* value;
  if(statement->subject->type != RAPTOR_TERM_TYPE_URI ||
     statement->object->type != RAPTOR_TERM_TYPE_LITERAL ||
     strcmp((const char*)raptor_uri_as_string(statement->subject->value.uri),
            "http://example.org/later"))
    return;
  predicate = (const char*)raptor_uri_as_string(statement->predicate->value.uri);
  value = (const char*)statement->object->value.literal.string;
  if(!strcmp(predicate, "http://purl.org/rss/1.0/title") && !strcmp(value, "Later"))
    item->later++;
  if(!strcmp(predicate, "http://purl.org/dc/elements/1.1/date") &&
     !strcmp(value, "2026-01-01T00:00:00Z"))
    item->date++;
}

static int
check_later(void* data, int count)
{
  later_item* item = (later_item*)data;
  if(item->later != 1)
    return 1;
#if defined(HAVE_RAPTOR_PARSE_DATE) || defined(HAVE_INN_PARSEDATE) || defined(HAVE_CURL_CURL_H)
  if(item->date != 1)
    return 1;
#endif
  return 0;
}

/* The first date cannot be converted.  The second item must still appear
 * with its title and, when a date parser is built in, its Dublin Core
 * date, so that a parser that silently drops the rest of the feed cannot
 * pass. */
static int
test_rss2(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rss version='2.0' xmlns:dc='http://purl.org/dc/elements/1.1/'><channel><title>T</title>"
    "<link>http://example.org/</link><description>D</description>"
    "<item><title>I</title><link>http://example.org/i</link><guid isPermaLink='false'>g1</guid>"
    "<dc:creator>me</dc:creator><enclosure url='http://example.org/e.mp3' length='1' type='audio/mpeg'/>"
    "<category domain='d'>c</category><pubDate>not a date</pubDate></item>"
    "<item><title>Later</title><link>http://example.org/later</link>"
    "<pubDate>Thu, 01 Jan 2026 00:00:00 GMT</pubDate></item>"
    "</channel></rss>";
  later_item item;
  parser_sweep extra = { -1, record_later, NULL, sizeof(item), check_later };

  extra.data = &item;
  return sweep_parser(world, "rss-tag-soup", doc, &extra);
}


static int
test_atom(raptor_world* world)
{
  return sweep_parser(world, "rss-tag-soup", (const unsigned char*)
    "<feed xmlns='http://www.w3.org/2005/Atom'><id>http://example.org/</id>"
    "<title type='xhtml'><div xmlns='http://www.w3.org/1999/xhtml'>Ti<b>t</b>le</div></title>"
    "<updated>2026-01-01T00:00:00Z</updated><author><name>A</name><uri>http://example.org/a</uri></author>"
    "<link rel='self' href='http://example.org/feed'/>"
    "<entry><id>http://example.org/e1</id><title>E</title><updated>2026-01-01T00:00:00Z</updated>"
    "<link href='http://example.org/e1'/><summary type='html'>&lt;b&gt;s&lt;/b&gt;</summary>"
    "<category term='t' scheme='http://example.org/s' label='l'/></entry></feed>", NULL);
}


static int
test_xhtml_writer(raptor_world* world)
{
  return check_writer_parser(world, "rss-tag-soup", (const unsigned char*)
    "<feed xmlns='http://www.w3.org/2005/Atom'><id>http://example.org/</id>"
    "<title type='xhtml'><div xmlns='http://www.w3.org/1999/xhtml'>Title</div>"
    "</title></feed>");
}


/* Attributes are matched by local name, so an attribute in another
 * namespace gives a field of its element a second time.  The element
 * must go on owning one value and one XML writer, whether the second
 * one can be allocated or not.  A value that is lost shows as a lost
 * block under a memory checker only.  The last value is the one that is
 * used, as it was before the first was released. */
typedef struct {
  int term;
  int scheme;
  int other;
} category_values;

static void
record_category(void* data, raptor_statement* statement)
{
  category_values* values = (category_values*)data;
  const char* predicate;
  predicate = (const char*)raptor_uri_as_string(statement->predicate->value.uri);
  if(!strcmp(predicate, "http://www.w3.org/2005/Atomterm")) {
    if(statement->object->type == RAPTOR_TERM_TYPE_LITERAL &&
       !strcmp((const char*)statement->object->value.literal.string, "bye"))
      values->term++;
    else
      values->other++;
  }
  if(!strcmp(predicate, "http://www.w3.org/2005/Atomscheme")) {
    if(statement->object->type == RAPTOR_TERM_TYPE_URI &&
       !strcmp((const char*)raptor_uri_as_string(statement->object->value.uri),
               "http://example.org/t"))
      values->scheme++;
    else
      values->other++;
  }
}

static int
check_category(void* data, int count)
{
  category_values* values = (category_values*)data;
  return values->term != 1 || values->scheme != 1 || values->other;
}

static int
test_repeated_attributes(raptor_world* world)
{
  category_values values;
  parser_sweep extra = { -1, record_category, NULL, sizeof(values),
                         check_category };

  extra.data = &values;
  return sweep_parser(world, "rss-tag-soup", (const unsigned char*)
    "<feed xmlns='http://www.w3.org/2005/Atom' xmlns:ext='http://example.org/ext#'>"
    "<id>http://example.org/</id>"
    "<title type='xhtml' ext:type='xhtml'><div xmlns='http://www.w3.org/1999/xhtml'>Title</div></title>"
    "<updated>2026-01-01T00:00:00Z</updated>"
    "<entry><id>http://example.org/e1</id><title>E</title><updated>2026-01-01T00:00:00Z</updated>"
    "<category term='hello' ext:term='bye' scheme='http://example.org/s'"
    " ext:scheme='http://example.org/t'/></entry></feed>", &extra);
}


/* This parser takes what it could read of a feed that is not well-formed
 * XML: the error is reported once, the triples of what came before it
 * are generated and the parse does not fail.  An allocation that fails is
 * another matter, and must not be taken for such an error: then the
 * parse fails, with nothing reported about the input.  The input here
 * stops inside XHTML content that is copied through an XML writer, and
 * each allocation of reading it is failed in turn.
 *
 * One of them is for the message of the error.  Nothing of the feed is
 * lost when that one fails, so that pass is like the one with no failure
 * and must give all that it does. */
static int
test_truncated(raptor_world* world)
{
  static const unsigned char doc[] =
    "<feed xmlns='http://www.w3.org/2005/Atom'><id>http://example.org/</id>"
    "<title type='xhtml'><div xmlns='http://www.w3.org/1999/xhtml'>"
    "some <b>bold</b> text<!-- comment --> and <i>unfinished";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  char expected_text[sizeof(log_text)];
  int expected = 0;
  int bare = 0;
  int index;
  int failed = 1;

  /* The first pass, at index 0, has no failure */
  for(index = 0; base; index++) {
    raptor_parser* parser = raptor_new_parser(world, "rss-tag-soup");
    int count = 0;
    int rc;

    if(!parser)
      break;
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    logs = injected = late_logs = 0;
    log_text[0] = '\0';
    rc = raptor_parser_parse_start(parser, base);
    if(!rc) {
      remaining = index;
      rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
      remaining = 0;
    }
    raptor_free_parser(parser);
    if(!index) {
      expected = count;
      strcpy(expected_text, log_text);
    }
    if((rc ? (!injected || count > expected) :
             (logs != 1 || !count || count != expected)) ||
       check_late_logs(expected_text)) {
      fprintf(stderr, "Truncated feed allocation %d failed (rc %d, injected "
              "%d, logs %d, statements %d of %d)\n", index, rc, injected,
              logs, count, expected);
      break;
    }
    bare += late_logs;
    if(index && !injected) {
      /* the pass that lost the message of the error was among them */
      failed = index == 1 || !bare;
      break;
    }
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The call of libxml that reads a document returns what it does when
 * libxml has no memory left.  That is not an error in the feed for this
 * parser to pass over: the parse fails and nothing is generated. */
static int
test_xml_memory(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rss version=\"2.0\"><channel><title>T</title>"
    "<link>http://example.org/</link></channel></rss>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "rss-tag-soup");
  int count = 0;
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    injected = 0;
    armed.chunk = 1;
    failed = !raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
             !injected || count;
    /* Without that the same feed is read */
    if(!failed)
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
               !count;
    armed.chunk = 0;
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Count the messages that are not about memory, keeping the last */
static void
count_other_logs(void* data, raptor_log_message* message)
{
  if(message->text && strstr(message->text, "emory"))
    return;
  (*(int*)data)++;
  log_text[0] = '\0';
  if(message->text)
    strncat(log_text, message->text, sizeof(log_text) - 1);
}

/* libxml fails an allocation of its own: the buffer that it copies a
 * chunk into, here one too large for any buffer it starts with.  It
 * tells its error handler, and ends the call as it does when the input
 * ends, with a result that is not the one for a lack of memory.  The
 * chunk must fail, and so must the end of the feed, with nothing
 * generated.  This is so for the chunk that makes the XML parser of the
 * document, for one after it, and for one that is the whole document,
 * where the end must not be given to an XML parser that did not read
 * the document: nothing may be logged but what libxml says about
 * memory.  A libxml that makes no allocation of that size tests
 * nothing. */
static int
test_xml_buffer(raptor_world* world)
{
  static const char head[] =
    "<rss version=\"2.0\"><channel><title>T</title>"
    "<link>http://example.org/</link><!-- ";
  static const char tail[] = " --></channel></rss>";
  const size_t head_len = sizeof(head) - 1;
  const size_t fill = 200000;
  const size_t len = head_len + fill + sizeof(tail) - 1;
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  unsigned char* doc = (unsigned char*)malloc(len + 1);
  int mode;
  int failed = !base || !doc;

  if(doc) {
    memcpy(doc, head, head_len);
    memset(doc + head_len, 'x', fill);
    memcpy(doc + head_len + fill, tail, sizeof(tail));
  }
  /* The large chunk is the first of its document, then the second,
   * then the only one */
  for(mode = 0; mode < 3 && !failed; mode++) {
    raptor_parser* parser = raptor_new_parser(world, "rss-tag-soup");
    size_t offset = mode == 1 ? head_len : 0;
    int count = 0;
    int others = 0;
    int rc;
    int end;

    if(!parser || raptor_parser_parse_start(parser, base) ||
       (mode == 1 && raptor_parser_parse_chunk(parser, doc, head_len, 0)) ||
       hook_xml_allocator(1)) {
      failed = 1;
    } else {
      raptor_parser_set_statement_handler(parser, &count, count_statement);
      raptor_world_set_log_handler(world, &others, count_other_logs);
      injected = 0;
      log_text[0] = '\0';
      armed.xml_least = 65536;
      rc = raptor_parser_parse_chunk(parser, doc + offset, len - offset,
                                     mode == 2);
      armed.xml_least = 0;
      hook_xml_allocator(0);
      /* A feed that was read to its end in that chunk is not ended
       * again, which could deliver what the chunk should have */
      end = (mode == 2 && !injected) ? 0 :
            raptor_parser_parse_chunk(parser, NULL, 0, 1);
      raptor_world_set_log_handler(world, NULL, count_logs);
      if(!injected) {
        fprintf(stderr, "libxml made no large allocation: not tested\n");
        failed = rc || end || !count || others;
      }
      if(failed || (injected && (!rc || !end || count || others))) {
        fprintf(stderr, "Feed chunk %d with no buffer failed (rc %d, end "
                "%d, statements %d, other messages %d, last %s)\n", mode,
                rc, end, count, others, log_text);
        failed = 1;
      }
    }
    if(parser)
      raptor_free_parser(parser);
  }
  if(doc)
    free(doc);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The same from the call of libxml that reads an external entity, here
 * the title of a channel.  The entity then has nothing to stand for it,
 * which libxml reports as an error in the document, and this parser
 * would read on from one of those. */
static int
test_entity_memory(raptor_world* world)
{
  static const unsigned char doc[] =
    "<!DOCTYPE rss [<!ENTITY ext SYSTEM 'raptor-faults-no-such-entity.xml'>]>"
    "<rss version=\"2.0\"><channel><title>&ext;</title>"
    "<link>http://example.org/</link></channel></rss>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "rss-tag-soup");
  int count = 0;
  int rc = 0;
  int failed = 1;

  if(parser && base &&
     !raptor_parser_set_option(parser, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES,
                               NULL, 1) &&
     !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    logs = injected = 0;
    armed.entity = 1;
    rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
    failed = armed.entity || !injected || !rc || count || logs;
    if(failed)
      fprintf(stderr, "Feed entity with no memory failed (rc %d, injected "
              "%d, logs %d, statements %d, unused %d)\n", rc, injected, logs,
              count, armed.entity);
    armed.entity = 0;
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* What the statements of a feed were like: how many, how many lacked a
 * term, how many made anything the first member of a sequence, how many
 * of those made something other than the item of the feed below that
 * member, and how many made anything a second member. */
struct statement_kinds {
  int count;
  int incomplete;
  int first;
  int other;
  int second;
};

static void
count_kinds(void* data, raptor_statement* statement)
{
  struct statement_kinds* kinds = (struct statement_kinds*)data;

  kinds->count++;
  if(!statement->subject || !statement->predicate || !statement->object) {
    kinds->incomplete++;
    return;
  }
  if(statement->predicate->type == RAPTOR_TERM_TYPE_URI) {
    static const char rdf[] = "http://www.w3.org/1999/02/22-rdf-syntax-ns#";
    const char* predicate;
    predicate = (const char*)raptor_uri_as_string(statement->predicate->value.uri);
    if(strncmp(predicate, rdf, sizeof(rdf) - 1))
      return;
    predicate += sizeof(rdf) - 1;
    if(!strcmp(predicate, "_2")) {
      kinds->second++;
    } else if(!strcmp(predicate, "_1")) {
      kinds->first++;
      if(statement->object->type != RAPTOR_TERM_TYPE_URI ||
         strcmp((const char*)raptor_uri_as_string(statement->object->value.uri),
                "http://example.org/1"))
        kinds->other++;
    }
  }
}

/* An item with nothing in it has no identifier.  It is not a member of
 * the sequence of items, which used to get a statement with no object
 * for it, and the item after it is the first member. */
static int
test_empty_item(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rss version=\"2.0\"><channel><title>T</title>"
    "<link>http://example.org/</link><item/><item><title>I</title>"
    "<link>http://example.org/1</link></item></channel></rss>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "rss-tag-soup");
  struct statement_kinds kinds = { 0, 0, 0, 0, 0 };
  int rc = 0;
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &kinds, count_kinds);
    injected = 0;
    rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
    failed = rc || injected || !kinds.count || kinds.incomplete ||
             kinds.first != 1 || kinds.other || kinds.second;
    if(failed)
      fprintf(stderr, "Empty item failed (rc %d, statements %d, incomplete "
              "%d, first members %d, of another object %d, second members "
              "%d)\n", rc, kinds.count, kinds.incomplete, kinds.first,
              kinds.other, kinds.second);
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* An item with no usable link is an error in the feed.  It is reported,
 * the triples of the channel before it are generated and the parse does
 * not fail, which is for an allocation that failed. */
static int
test_identifier(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rss version=\"2.0\"><channel><title>T</title>"
    "<link>http://example.org/</link><item><title>I</title><link></link>"
    "</item></channel></rss>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "rss-tag-soup");
  int count = 0;
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    logs = injected = 0;
    failed = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
             logs != 1 || injected || !count;
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Items already read from a feed that the application gives up on must
 * not be emitted with the next feed given to the same parser, nor may
 * the first feed's format decide how the second is read. */
static int
test_restart(raptor_world* world)
{
  static const unsigned char partial[] =
    "<feed xmlns='http://www.w3.org/2005/Atom'><id>http://example.org/old</id>"
    "<title>Old</title><entry><id>http://example.org/old1</id>"
    "<title>Old entry</title></entry><entry><title>unfinished";
  static const unsigned char valid[] =
    "<rss version='2.0'><channel><title>New</title>"
    "<link>http://example.org/new</link><description>D</description>"
    "<item><title>New item</title><link>http://example.org/new1</link></item>"
    "</channel></rss>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int expected = 0;
  int count = 0;
  int pass;
  int failed = !base;

  /* Read the second feed alone first to learn what it produces. */
  for(pass = 0; pass < 2 && !failed; pass++) {
    raptor_parser* parser = raptor_new_parser(world, "rss-tag-soup");
    if(!parser) {
      failed = 1;
      break;
    }
    raptor_parser_set_statement_handler(parser, pass ? &count : &expected,
                                        count_statement);
    /* The first feed is not ended, so nothing is generated from it */
    if(pass)
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, partial, sizeof(partial) - 1, 0) ||
               count;
    logs = 0;
    if(!failed)
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, valid, sizeof(valid) - 1, 1) ||
               logs;
    raptor_free_parser(parser);
  }
  if(base)
    raptor_free_uri(base);
  return failed || !expected || count != expected;
}


/* Making a feed parser sets up tables that all feed parsers and
 * serializers of a world share, and a namespace stack, namespaces and an
 * XML parser of its own.  Fail each allocation of that in turn: there
 * must be no parser, and what the failed attempt left behind in the
 * world must not keep the next parser from reading a feed. */
static int
test_constructor(raptor_world* world)
{
  static const unsigned char doc[] =
    "<rss version='2.0'><channel><title>T</title>"
    "<link>http://example.org/</link><description>D</description>"
    "</channel></rss>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int index;
  int failed = 1;

  for(index = 1; base && index <= 500; index++) {
    raptor_parser* parser;
    int count = 0;
    int bad;

    logs = injected = 0;
    remaining = index;
    parser = raptor_new_parser(world, "rss-tag-soup");
    remaining = 0;
    bad = logs || (!parser) != injected || (!injected && index == 1);
    if(parser)
      raptor_free_parser(parser);
    if(!bad) {
      parser = raptor_new_parser(world, "rss-tag-soup");
      if(parser)
        raptor_parser_set_statement_handler(parser, &count, count_statement);
      bad = !parser || raptor_parser_parse_start(parser, base) ||
            raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
            count <= 0 || logs;
      if(parser)
        raptor_free_parser(parser);
    }
    if(bad) {
      fprintf(stderr, "Feed parser construction failed at allocation %d "
              "(logs %d, statements %d)\n", index, logs, count);
      break;
    }
    if(!injected) {
      failed = 0;
      break;
    }
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


const fault_test tests_rss[] = {
  { "rss1", test_rss1 },
  { "rss2", test_rss2 },
  { "atom", test_atom },
  { "xhtml-writer", test_xhtml_writer },
  { "repeated-attributes", test_repeated_attributes },
  { "truncated", test_truncated },
  { "xml-memory", test_xml_memory },
  { "xml-buffer", test_xml_buffer },
  { "entity-memory", test_entity_memory },
  { "empty-item", test_empty_item },
  { "identifier", test_identifier },
  { "restart", test_restart },
  { "constructor", test_constructor },
  TEST_END
};

#else

/* A build without the RSS and Atom parser has none of these tests */
const fault_test tests_rss[] = { TEST_END };

#endif
