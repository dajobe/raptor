/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue142_sax2.c - Issue 142 tests of the SAX2 layer over libxml2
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

#include "issue142.h"


/* Fail each allocation made while reading a small document in turn.  With
 * a base URI the document is followed by an empty final chunk, as in
 * streaming, and it is the result of that chunk that counts: sending EOF
 * must not turn a failed parse into success. */
static int
sweep_document(raptor_world* world, int streaming)
{
  static const unsigned char doc[] =
    "<a xmlns:t='urn:t:' xml:base='http://example.org/'>"
    "<t:b xml:lang='en' t:x='one' y='two'/></a>";
  enum { limit = 200 };
  raptor_uri* base = NULL;
  int index;
  int failed = 1;

  if(streaming) {
    base = raptor_new_uri(world, (const unsigned char*)"http://example.org/s");
    if(!base)
      return 1;
  }
  for(index = 1; index <= limit; index++) {
    raptor_locator locator = { 0 };
    raptor_sax2* sax = raptor_new_sax2(world, &locator, NULL);
    int rc;
    int unreported = 0;

    if(!sax)
      break;
    injected = logs = 0;
    remaining = index;
    raptor_sax2_parse_start(sax, base);
    rc = raptor_sax2_parse_chunk(sax, doc, sizeof(doc) - 1, !streaming);
    if(streaming) {
      /* The chunk in which an allocation failed must say so itself,
       * and the EOF after it must still fail. */
      int chunk_rc = rc;
      unreported = injected && !chunk_rc;
      rc = raptor_sax2_parse_chunk(sax, NULL, 0, 1);
      if(chunk_rc && !rc)
        unreported = 1;
    }
    remaining = 0;
    raptor_free_sax2(sax);
    if(logs || unreported || !!rc != injected || (!injected && index == 1)) {
      fprintf(stderr, "SAX2 %s allocation %d failed (rc %d logs %d)\n",
              streaming ? "streaming" : "document", index, rc, logs);
      break;
    }
    if(!injected) {
      failed = 0;
      break;
    }
  }
  if(index > limit)
    fprintf(stderr, "SAX2 sweep never reached its success case\n");
  if(base)
    raptor_free_uri(base);
  return failed;
}

static int
test_document(raptor_world* world)
{
  return sweep_document(world, 0);
}

static int
test_streaming(raptor_world* world)
{
  return sweep_document(world, 1);
}


/* Exercise failures both during initial callbacks and while formatting
 * the diagnostic that an uninjected parse must give at EOF.  A failure
 * of the first kind must not be taken for the document ending early.
 * One of the second kind leaves the diagnostic to be given without the
 * message made for it: see check_late_logs(). */
static int
test_truncated(raptor_world* world)
{
  static const unsigned char doc[] = "<a xmlns:t='urn:t:'><t:b xml:lang='en'>";
  raptor_locator locator = { 0 };
  char expected[sizeof(log_text)];
  int bare = 0;
  int index;

  /* The first pass, at index 0, has no failure */
  for(index = 0; ; index++) {
    raptor_sax2* sax = raptor_new_sax2(world, &locator, NULL);
    int rc;
    if(!sax)
      return 1;
    raptor_sax2_parse_start(sax, NULL);
    logs = injected = late_logs = 0;
    log_text[0] = '\0';
    remaining = index;
    rc = raptor_sax2_parse_chunk(sax, doc, sizeof(doc) - 1, 1);
    remaining = 0;
    raptor_free_sax2(sax);
    if(!index) {
      if(!rc || logs != 1)
        return 1;
      strcpy(expected, log_text);
      continue;
    }
    if(!injected)
      return !rc || logs != 1 || !bare;
    if(!rc || check_late_logs(expected)) {
      fprintf(stderr, "Truncated XML allocation %d rc %d logs %d (%s)\n",
              index, rc, logs, log_text);
      return 1;
    }
    bare += late_logs;
  }
}


/* A failed first chunk leaves no libxml context.  A subsequent EOF must
 * preserve the failure without diagnosing an empty document. */
static int
test_context(raptor_world* world)
{
  raptor_locator locator = { 0 };
  raptor_sax2* sax = raptor_new_sax2(world, &locator, NULL);
  int failed;
  if(!sax)
    return 1;
  logs = injected = 0;
  raptor_sax2_parse_start(sax, NULL);
  fail_context = 1;
  failed = !raptor_sax2_parse_chunk(sax, (const unsigned char*)"<a/>", 4, 0) ||
           !raptor_sax2_parse_chunk(sax, NULL, 0, 1) || !injected || logs;
  fail_context = 0;
  raptor_free_sax2(sax);
  return failed;
}


/* A document with nothing in it is an error that is diagnosed once.  It
 * is kept like any other failure, so the calls after it fail without
 * saying it again and without starting to parse what they are given.
 * Only the last chunk can show that: an empty chunk before it, whether
 * first or in the middle of the document, changes nothing. */
static int
test_empty(raptor_world* world)
{
  raptor_locator locator = { 0 };
  raptor_sax2* sax = raptor_new_sax2(world, &locator, NULL);
  int failed;
  if(!sax)
    return 1;
  logs = injected = 0;
  raptor_sax2_parse_start(sax, NULL);
  failed = !raptor_sax2_parse_chunk(sax, NULL, 0, 1) || logs != 1 ||
           !raptor_sax2_parse_chunk(sax, NULL, 0, 1) ||
           !raptor_sax2_parse_chunk(sax, (const unsigned char*)"<a/>", 4, 1) ||
           logs != 1;
  if(!failed) {
    /* and a new start clears it */
    raptor_sax2_parse_start(sax, NULL);
    failed = raptor_sax2_parse_chunk(sax, (const unsigned char*)"<a/>", 4, 1) ||
             logs != 1;
  }
  if(!failed) {
    /* Empty chunks that are not the last neither start nor end one */
    raptor_sax2_parse_start(sax, NULL);
    failed = raptor_sax2_parse_chunk(sax, NULL, 0, 0) ||
             raptor_sax2_parse_chunk(sax, (const unsigned char*)"<a>", 3, 0) ||
             raptor_sax2_parse_chunk(sax, NULL, 0, 0) ||
             raptor_sax2_parse_chunk(sax, (const unsigned char*)"</a>", 4, 1) ||
             logs != 1;
  }
  raptor_free_sax2(sax);
  return failed;
}


/* A parse may be started again with the base URI that was in scope in
 * the document it abandons.  An open element of that document owns the
 * URI, so it has to be held before the element is released: Valgrind
 * checks that, and the new document must have the same base. */
static int
test_restart_base(raptor_world* world)
{
  static const unsigned char doc[] =
    "<a xml:base='http://example.org/base/'><b>";
  raptor_locator locator = { 0 };
  raptor_sax2* sax = raptor_new_sax2(world, &locator, NULL);
  raptor_uri* base;
  int failed = 1;

  if(!sax)
    return 1;
  logs = injected = 0;
  raptor_sax2_parse_start(sax, NULL);
  /* The first chunk only primes the XML parser; the second is parsed */
  if(!raptor_sax2_parse_chunk(sax, doc, sizeof(doc) - 1, 0) &&
     !raptor_sax2_parse_chunk(sax, (const unsigned char*)"<c>", 3, 0)) {
    base = raptor_sax2_inscope_base_uri(sax);
    if(base) {
      raptor_sax2_parse_start(sax, base);
      base = raptor_sax2_inscope_base_uri(sax);
      failed = !base ||
               strcmp((const char*)raptor_uri_as_string(base),
                      "http://example.org/base/") ||
               raptor_sax2_parse_chunk(sax, (const unsigned char*)"<c/>", 4, 1) ||
               logs;
    }
  }
  raptor_free_sax2(sax);
  return failed;
}


static void
count_element(void* data, raptor_xml_element* element)
{
  (*(int*)data)++;
}

/* A prefix declared with no namespace name is an error in the document.
 * It is reported once, the declaration is ignored and the rest of the
 * document is read.  It gives no namespace, as a failed allocation does,
 * and must not be taken for one, which fails the parse. */
static int
test_empty_prefix(raptor_world* world)
{
  static const unsigned char doc[] =
    "<a xmlns:p='' xmlns:q='urn:q:'><q:b/></a>";
  raptor_locator locator = { 0 };
  int elements = 0;
  raptor_sax2* sax = raptor_new_sax2(world, &locator, &elements);
  int rc;

  if(!sax)
    return 1;
  raptor_sax2_set_start_element_handler(sax, count_element);
  raptor_sax2_parse_start(sax, NULL);
  logs = 0;
  rc = raptor_sax2_parse_chunk(sax, doc, sizeof(doc) - 1, 1);
  raptor_free_sax2(sax);
  if(rc || logs != 1 || elements != 2) {
    fprintf(stderr, "Empty prefix failed (rc %d, logs %d, elements %d)\n",
            rc, logs, elements);
    return 1;
  }
  return 0;
}


/* Internal entry point of the statically linked library */
int raptor_sax2_set_option(raptor_sax2*, raptor_option, char*, int);

typedef struct {
  const char* expected; /* The only URI that the parser may ask about */
  int refuse;           /* What the filter answers */
  int asked;            /* How often the filter was asked */
  int other;            /* How often that was about another URI */
} entity_filter;

/* Note what the parser asks about, and answer as the test says */
static int
check_entity_uri(void* data, raptor_uri* uri)
{
  entity_filter* filter = (entity_filter*)data;

  filter->asked++;
  if(strcmp((const char*)raptor_uri_as_string(uri), filter->expected))
    filter->other++;
  return filter->refuse;
}

/* Count the messages of every level, as a warning is a diagnostic too */
static void
count_all_logs(void* data, raptor_log_message* message)
{
  logs++;
}

/* Fail each allocation of a document with an external entity, whose file
 * does not exist: an attempt to load it is diagnosed.  A pass that
 * succeeds had no failure, has asked the filter once and loaded nothing.
 * No pass asks the filter about any URI but @expected, so an allocation
 * cannot change what the application is asked.  A pass that fails had an
 * allocation fail, and in at least one of them the filter was never
 * asked. */
static int
sweep_entity_policy(raptor_world* world, const unsigned char* doc,
                    raptor_uri* base, const char* expected)
{
  size_t length = strlen((const char*)doc);
  int unchecked = 0;
  int index;
  int failed = 0;

  for(index = 1; !failed; index++) {
    raptor_locator locator = { 0 };
    raptor_sax2* sax = raptor_new_sax2(world, &locator, NULL);
    entity_filter filter = { 0 };
    int rc;

    if(!sax) {
      failed = 1;
      break;
    }
    filter.expected = expected;
    filter.refuse = 1;
    raptor_sax2_set_option(sax, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES, NULL, 1);
    raptor_sax2_set_uri_filter(sax, check_entity_uri, &filter);
    raptor_sax2_parse_start(sax, base);
    injected = logs = 0;
    remaining = index;
    rc = raptor_sax2_parse_chunk(sax, doc, length, 1);
    remaining = 0;
    raptor_free_sax2(sax);
    if(rc && !filter.asked)
      unchecked++;
    if(logs || (rc && !injected) || (!rc && injected) ||
       (!rc && filter.asked != 1) || filter.other ||
       (!injected && index == 1)) {
      fprintf(stderr, "Entity policy allocation %d failed (rc %d, injected %d, "
              "logs %d, filter asked %d, about another URI %d)\n", index, rc,
              injected, logs, filter.asked, filter.other);
      failed = 1;
    }
    if(!injected)
      break;
  }
  if(!failed && !unchecked) {
    fprintf(stderr, "Entity policy check was never failed\n");
    failed = 1;
  }
  return failed;
}

/* An external entity is loaded only if the options and the filter of the
 * application allow its URI, and the check needs that URI as an object.
 * When it cannot be made, nothing may be loaded and the parse fails: the
 * check used to count as passed, with the filter never asked.  The URI
 * of the first document names a local file in a way that the check puts
 * in the usual form, which takes an allocation: when that failed, the
 * filter used to be asked about the URI as the document wrote it.  The
 * second document has no base URI.  Its entity is a file of the current
 * directory, which is a URI that the filter can be asked about and not
 * a failed check. */
static int
test_entity_policy(raptor_world* world)
{
  static const unsigned char absolute[] =
    "<!DOCTYPE a [<!ENTITY ext SYSTEM "
    "'file://localhost/nonexistent/raptor-issue142/ext.xml'>]><a>&ext;</a>";
  static const unsigned char relative[] =
    "<!DOCTYPE a [<!ENTITY ext SYSTEM "
    "'raptor-issue142-absent.xml'>]><a>&ext;</a>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/s");
  unsigned char* absent = raptor_uri_filename_to_uri_string("raptor-issue142-absent.xml");
  int failed = !base || !absent;

  raptor_world_set_log_handler(world, NULL, count_all_logs);
  if(!failed)
    failed = sweep_entity_policy(world, absolute, base,
                                 "file:///nonexistent/raptor-issue142/ext.xml");
  if(!failed)
    failed = sweep_entity_policy(world, relative, NULL, (const char*)absent);
  raptor_world_set_log_handler(world, NULL, count_logs);
  if(absent)
    raptor_free_memory(absent);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* A refused entity is replaced by an empty text that libxml makes, where
 * the allocation counter does not reach.  When that cannot be made the
 * entity has nothing to stand for it, so the parse fails in that chunk
 * and is still failed at the end of the document: the entity used to be
 * handed back without it and the document seemed complete. */
static int
test_entity_replacement(raptor_world* world)
{
  static const unsigned char start[] =
    "<!DOCTYPE a [<!ENTITY ext SYSTEM "
    "'file:///nonexistent/raptor-issue142/ext.xml'>]><a>";
  static const unsigned char rest[] = "&ext;</a>";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/s");
  raptor_locator locator = { 0 };
  entity_filter filter = { 0 };
  raptor_sax2* sax;
  int rc;
  int end;

  if(!base)
    return 1;
  sax = raptor_new_sax2(world, &locator, NULL);
  if(!sax) {
    raptor_free_uri(base);
    return 1;
  }
  filter.expected = "file:///nonexistent/raptor-issue142/ext.xml";
  filter.refuse = 1;
  raptor_world_set_log_handler(world, NULL, count_all_logs);
  raptor_sax2_set_option(sax, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES, NULL, 1);
  raptor_sax2_set_uri_filter(sax, check_entity_uri, &filter);
  raptor_sax2_parse_start(sax, base);
  injected = logs = 0;
  /* The first chunk only primes the XML parser; the second is parsed */
  rc = raptor_sax2_parse_chunk(sax, start, sizeof(start) - 1, 0);
  fail_text = 1;
  if(!rc)
    rc = raptor_sax2_parse_chunk(sax, rest, sizeof(rest) - 1, 0);
  end = raptor_sax2_parse_chunk(sax, NULL, 0, 1);
  raptor_world_set_log_handler(world, NULL, count_logs);
  raptor_free_sax2(sax);
  raptor_free_uri(base);
  if(fail_text || !injected || !rc || !end || logs || filter.asked != 1 ||
     filter.other) {
    fprintf(stderr, "Entity replacement failed (rc %d, end %d, injected %d, "
            "logs %d, filter asked %d, about another URI %d, unused %d)\n",
            rc, end, injected, logs, filter.asked, filter.other, fail_text);
    fail_text = 0;
    return 1;
  }
  return 0;
}


/* libxml says that it had no memory left for reading an external
 * entity.  That is not an entity with nothing to stand for it, which is
 * an error in the document: the parse fails and reports no such error.
 * The entity is on the network, where nothing is fetched, because the
 * call that would is the one that fails. */
static int
test_entity_memory(raptor_world* world)
{
  static const unsigned char doc[] =
    "<!DOCTYPE a [<!ENTITY ext SYSTEM 'raptor-issue142-no-such-entity.xml'>]>"
    "<a>&ext;</a>";
  raptor_locator locator = { 0 };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_sax2* sax = raptor_new_sax2(world, &locator, NULL);
  int rc = 0;
  int failed = 1;

  if(sax && base) {
    raptor_sax2_set_option(sax, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES, NULL, 1);
    raptor_sax2_parse_start(sax, base);
    logs = injected = 0;
    fail_entity = 1;
    rc = raptor_sax2_parse_chunk(sax, doc, sizeof(doc) - 1, 1);
    failed = fail_entity || !injected || !rc || logs;
    if(failed)
      fprintf(stderr, "Entity with no memory failed (rc %d, injected %d, "
              "logs %d, unused %d)\n", rc, injected, logs, fail_entity);
    fail_entity = 0;
  }
  if(sax)
    raptor_free_sax2(sax);
  if(base)
    raptor_free_uri(base);
  return failed;
}


static int write_entity_file(char* name);
static void count_text(void* data, raptor_xml_element* element,
                       const unsigned char* text, int length);

/* libxml fails an allocation of its own while it reads an external
 * entity, the first node that it makes for one, and what the call then
 * returns need not say so: some versions return an internal error.  The
 * entity is handed back with nothing to stand for it, which is not to be
 * reported as an entity that the document did not define, and the parse
 * fails.  The document is read once with no failure first, which gets
 * what libxml sets up once in a process out of the way and shows that
 * the entity is read.  A libxml that allocates no such node tests
 * nothing. */
static int
test_entity_node(raptor_world* world)
{
  char name[40];
  char doc[120];
  unsigned char* uri;
  const char* identifier;
  int pass;
  int failed = 0;

  if(write_entity_file(name))
    return 1;
  uri = raptor_uri_filename_to_uri_string(name);
  identifier = uri ? strrchr((const char*)uri, '/') : NULL;
  if(!identifier)
    failed = 1;
  else
    sprintf(doc, "<!DOCTYPE a [<!ENTITY ext SYSTEM '%.40s'>]><a>&ext;</a>",
            identifier + 1);
  for(pass = 0; pass < 2 && !failed; pass++) {
    raptor_locator locator = { 0 };
    int text = 0;
    raptor_sax2* sax = raptor_new_sax2(world, &locator, &text);
    int rc;

    if(!sax || hook_xml_allocator(1)) {
      if(sax)
        raptor_free_sax2(sax);
      failed = 1;
      break;
    }
    raptor_sax2_set_option(sax, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES, NULL, 1);
    raptor_sax2_set_characters_handler(sax, count_text);
    raptor_sax2_parse_start(sax, NULL);
    logs = injected = 0;
    log_text[0] = '\0';
    fail_entity = pass ? 2 : 0;
    rc = raptor_sax2_parse_chunk(sax, (const unsigned char*)doc, strlen(doc), 1);
    hook_xml_allocator(0);
    raptor_free_sax2(sax);
    if(!pass)
      failed = rc || logs || !text;
    else if(fail_entity)
      failed = 1;
    else if(!injected) {
      fprintf(stderr, "libxml made no node for an entity: not tested\n");
      failed = rc || logs || !text;
    } else
      failed = !rc || text || strstr(log_text, "not defined");
    if(failed)
      fprintf(stderr, "Entity node pass %d failed (rc %d, injected %d, text "
              "%d, logs %d, last %s, entity %s)\n", pass, rc, injected, text,
              logs, log_text, fail_entity ? "not read" : "read");
    fail_entity = 0;
  }
  if(uri)
    raptor_free_memory(uri);
  remove(name);
  return failed;
}


/* A document that is read from a handler of another parse, and what
 * came of reading it */
struct nested_parse {
  raptor_world* world;
  const unsigned char* doc;
  size_t len;
  int elements;
  int runs;
  int rc;
  int hooked;
};

static void
parse_nested(void* data, raptor_xml_element* element)
{
  struct nested_parse* nested = (struct nested_parse*)data;
  raptor_locator locator = { 0 };
  raptor_sax2* sax;

  if(nested->elements++)
    return;
  sax = raptor_new_sax2(nested->world, &locator, NULL);
  if(!sax || hook_xml_allocator(1)) {
    if(sax)
      raptor_free_sax2(sax);
    return;
  }
  nested->hooked = 1;
  raptor_sax2_parse_start(sax, NULL);
  fail_xml_least = 65536;
  nested->rc = raptor_sax2_parse_chunk(sax, nested->doc, nested->len, 1);
  fail_xml_least = 0;
  hook_xml_allocator(0);
  raptor_free_sax2(sax);
  nested->runs++;
}

/* A handler of one parse reads another document with a parser of the
 * same world, and libxml has no memory for the buffer of that one.  The
 * world is what libxml reports that to, with no word of which parser it
 * was.  The parse inside must fail and the one around it must not: it
 * has lost nothing, and reads the rest of its document.  A libxml that
 * makes no allocation of that size tests only that both are read. */
static int
test_nested_memory(raptor_world* world)
{
  static const unsigned char doc[] = "<a><b/><c/></a>";
  static const char head[] = "<a><!-- ";
  static const char tail[] = " --></a>";
  const size_t head_len = sizeof(head) - 1;
  const size_t fill = 200000;
  struct nested_parse nested = { 0 };
  raptor_locator locator = { 0 };
  raptor_sax2* sax = raptor_new_sax2(world, &locator, &nested);
  unsigned char* inner = (unsigned char*)malloc(head_len + fill + sizeof(tail));
  int rc = 0;
  int failed = 1;

  if(sax && inner) {
    memcpy(inner, head, head_len);
    memset(inner + head_len, 'x', fill);
    memcpy(inner + head_len + fill, tail, sizeof(tail));
    nested.world = world;
    nested.doc = inner;
    nested.len = head_len + fill + sizeof(tail) - 1;
    raptor_sax2_set_start_element_handler(sax, parse_nested);
    raptor_sax2_parse_start(sax, NULL);
    injected = 0;
    rc = raptor_sax2_parse_chunk(sax, doc, sizeof(doc) - 1, 1);
    failed = !nested.hooked || nested.runs != 1 || rc ||
             nested.elements != 3;
    if(!failed && !injected) {
      fprintf(stderr, "libxml made no large allocation: not tested\n");
      failed = nested.rc;
    } else if(!failed)
      failed = !nested.rc;
    if(failed)
      fprintf(stderr, "Nested parse failed (rc %d, nested rc %d, runs %d, "
              "elements %d, injected %d)\n", rc, nested.rc, nested.runs,
              nested.elements, injected);
  }
  if(sax)
    raptor_free_sax2(sax);
  if(inner)
    free(inner);
  return failed;
}


/* Make a file in the current directory that holds a word, storing its
 * name in the 40 bytes at @name.  The name has a space, so that a URI
 * has to spell it another way, and a name is passed over when that
 * spelling is the name of some other file, which the parser would then
 * take the entity for.  Creating the file exclusively never takes over
 * one that is already there, and gives tests that run at the same time
 * different names.  The caller removes the file. */
static int
write_entity_file(char* name)
{
  int n;
  for(n = 0; n < 100; n++) {
    FILE* fh;
    sprintf(name, "raptor_issue142%%20entity.%d.tmp", n);
    /* asked the way the parser asks, and without opening anything */
    if(raptor_uri_filename_exists((const unsigned char*)name) > 0)
      continue;
    sprintf(name, "raptor_issue142 entity.%d.tmp", n);
    fh = fopen(name, "wx");
    if(fh) {
      int failed = fputs("loaded", fh) < 0;
      if(fclose(fh))
        failed = 1;
      if(failed) {
        remove(name);
        break;
      }
      return 0;
    }
  }
  fprintf(stderr, "No entity file could be written\n");
  return 1;
}

static void
count_text(void* data, raptor_xml_element* element, const unsigned char* text,
           int length)
{
  *(int*)data += length;
}

/* The entity of a document with no base URI is a file of the current
 * directory, and the application decides about it like any other: it is
 * loaded when the filter and the options allow the file, and it is not
 * when either refuses, which shows in whether its text arrives.  The
 * filter is asked each time, about the URI of that file and no other.
 * Such an entity used to be loaded with nobody asked, and then failed
 * the parse because its URI had nothing to be resolved against. */
static int
test_entity_load(raptor_world* world)
{
  char name[40];
  char doc[120];
  unsigned char* expected;
  const char* identifier;
  int failed = 0;
  int mode;

  if(write_entity_file(name))
    return 1;
  /* The system identifier is the name as its URI spells it */
  expected = raptor_uri_filename_to_uri_string(name);
  identifier = expected ? strrchr((const char*)expected, '/') : NULL;
  if(!identifier || !strchr(identifier, '%')) {
    fprintf(stderr, "Entity file %s has no URI to refer to it by\n", name);
    failed = 1;
  } else
    sprintf(doc, "<!DOCTYPE a [<!ENTITY ext SYSTEM '%.40s'>]><a>&ext;</a>",
            identifier + 1);

  raptor_world_set_log_handler(world, NULL, count_all_logs);
  /* Allowed, refused by the filter, and refused by the option */
  for(mode = 0; !failed && mode < 3; mode++) {
    raptor_locator locator = { 0 };
    entity_filter filter = { 0 };
    int text = 0;
    raptor_sax2* sax = raptor_new_sax2(world, &locator, &text);
    int rc;

    if(!sax) {
      failed = 1;
      break;
    }
    filter.expected = (const char*)expected;
    filter.refuse = mode == 1;
    raptor_sax2_set_option(sax, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES, NULL, 1);
    raptor_sax2_set_option(sax, RAPTOR_OPTION_NO_FILE, NULL, mode == 2);
    raptor_sax2_set_uri_filter(sax, check_entity_uri, &filter);
    raptor_sax2_set_characters_handler(sax, count_text);
    raptor_sax2_parse_start(sax, NULL);
    logs = 0;
    rc = raptor_sax2_parse_chunk(sax, (const unsigned char*)doc, strlen(doc), 1);
    raptor_free_sax2(sax);
    if(rc || logs || filter.asked != 1 || filter.other ||
       (mode ? text : !text)) {
      fprintf(stderr, "Entity load %d failed (rc %d, logs %d, filter asked "
              "%d, about another URI %d, text %d)\n", mode, rc, logs,
              filter.asked, filter.other, text);
      failed = 1;
    }
  }
  raptor_world_set_log_handler(world, NULL, count_logs);
  if(expected)
    raptor_free_memory(expected);
  remove(name);
  return failed;
}


const issue142_test tests_sax2[] = {
  { "document", test_document },
  { "streaming", test_streaming },
  { "truncated", test_truncated },
  { "context", test_context },
  { "empty", test_empty },
  { "restart-base", test_restart_base },
  { "empty-prefix", test_empty_prefix },
  { "entity-policy", test_entity_policy },
  { "entity-replacement", test_entity_replacement },
  { "entity-memory", test_entity_memory },
  { "entity-node", test_entity_node },
  { "nested-memory", test_nested_memory },
  { "entity-load", test_entity_load },
  TEST_END
};
