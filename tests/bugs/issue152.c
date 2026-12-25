/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue152.c - XML errors are reported by the world of the parser that
 * read the document, with the location of the error in it.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>

#include <libxml/parser.h>
#include <libxml/xmlerror.h>

#include "raptor2.h"

#if LIBXML_VERSION >= 21200
typedef const xmlError *error_ptr;
#else
typedef xmlErrorPtr error_ptr;
#endif

#define RDF_NS "http://www.w3.org/1999/02/22-rdf-syntax-ns#"
#define BASE_URI "http://example.org/doc"

/* The end tag that matches nothing is in line 4 of each document */
#define BAD_LINE 4
#define BAD_TEXT "tag mismatch"

typedef struct {
  const char *parser;
  const char *doc;
  /* errors that the parser itself reports for the document afterwards */
  int parser_errors;
} bad_document;

static const bad_document bad_documents[] = {
  { "rdfxml",
    "<?xml version=\"1.0\"?>\n"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\">\n"
    "  <rdf:Description rdf:about=\"http://example.org/s\">\n"
    "</rdf:RDF>\n", 0 },
  { "rss-tag-soup",
    "<?xml version=\"1.0\"?>\n"
    "<rss version=\"2.0\">\n"
    "  <channel>\n"
    "</rss>\n", 1 /* the channel has no identifier */ },
  { "rdfa",
    "<?xml version=\"1.0\"?>\n"
    "<html xmlns=\"http://www.w3.org/1999/xhtml\">\n"
    "  <body about=\"http://example.org/s\">\n"
    "</html>\n", 0 },
  { NULL, NULL, 0 }
};

static const char good_rdfxml[] =
  "<rdf:RDF xmlns:rdf=\"" RDF_NS "\">"
  "<rdf:Description rdf:about=\"http://example.org/s\"/></rdf:RDF>";


/* What the log handler of one world was given */
typedef struct {
  int messages;
  /* the error in line BAD_LINE of the document */
  int mismatches;
  int located;
  /* messages with a locator */
  int locators;
  char last[256];
} world_log;

static void
log_handler(void *data, raptor_log_message *message)
{
  world_log *log = (world_log*)data;
  raptor_locator *locator = message->locator;

  log->messages++;
  if(locator)
    log->locators++;
  if(message->text && strstr(message->text, BAD_TEXT)) {
    log->mismatches++;
    if(locator && locator->uri &&
       !strcmp((const char*)raptor_uri_as_string(locator->uri), BASE_URI) &&
       locator->line == BAD_LINE)
      log->located++;
  }
  raptor_snprintf(log->last, sizeof(log->last), "line %d: %s",
                  locator ? locator->line : -2,
                  message->text ? message->text : "");
}

static raptor_world*
open_world(world_log *log, int structured)
{
  raptor_world *world = raptor_new_world();

  memset(log, 0, sizeof(*log));
  if(!world)
    return NULL;
  /* This program goes on using libxml when the world is gone */
  raptor_world_set_flag(world, RAPTOR_WORLD_FLAG_LIBXML_SKIP_CLEANUP, 1);
  raptor_world_set_flag(world, RAPTOR_WORLD_FLAG_LIBXML_STRUCTURED_ERROR_SAVE,
                        structured);
  if(raptor_world_open(world)) {
    raptor_free_world(world);
    return NULL;
  }
  raptor_world_set_log_handler(world, log, log_handler);
  return world;
}

/* Parse a document in chunks of @size bytes, or in one if that is 0.
 * Returns non-0 if the parser could not be used.  The count of errors
 * that the parser gives is stored in @errors_p. */
static int
parse(raptor_world *world, const char *name, const char *doc, size_t size,
      int *errors_p)
{
  raptor_uri *base = raptor_new_uri(world, (const unsigned char*)BASE_URI);
  raptor_parser *parser = raptor_new_parser(world, name);
  size_t len = strlen(doc);
  int rc = 1;

  *errors_p = -1;
  if(!size)
    size = len;
  if(base && parser && !raptor_parser_parse_start(parser, base)) {
    size_t offset;

    for(offset = 0; offset < len; offset += size) {
      size_t n = len - offset < size ? len - offset : size;
      if(raptor_parser_parse_chunk(parser, (const unsigned char*)doc + offset,
                                   n, offset + n == len))
        break;
    }
    *errors_p = raptor_parser_get_error_count(parser);
    rc = 0;
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return rc;
}

/* Parse the malformed document in @world.  The error must reach the
 * handler of that world, once and with its location, and must not reach
 * that of @other.  The parser counts the errors that it reports itself
 * and not those of libxml, so the two make up all of the messages. */
static int
check_bad(const char *label, raptor_world *world, world_log *log,
          world_log *other, const bad_document *bad, size_t size)
{
  int others = other ? other->messages : 0;
  int errors;

  memset(log, 0, sizeof(*log));
  if(parse(world, bad->parser, bad->doc, size, &errors)) {
    fprintf(stderr, "%s: %s could not parse\n", label, bad->parser);
    return 1;
  }
  if(log->messages != 1 + bad->parser_errors || log->mismatches != 1 ||
     log->located != 1 || errors != bad->parser_errors ||
     (other && other->messages != others)) {
    fprintf(stderr,
            "%s: %s in chunks of %d: %d messages, %d of the error, %d located, "
            "last '%s'; %d errors counted; %d messages in the other world\n",
            label, bad->parser, (int)size, log->messages, log->mismatches,
            log->located, log->last, errors,
            other ? other->messages - others : 0);
    return 1;
  }
  return 0;
}

/* The same for every parser there is, with a document that has no
 * error after it */
static int
check_world(const char *label, raptor_world *world, world_log *log,
            world_log *other)
{
  const bad_document *bad;
  int errors;
  int failures = 0;

  for(bad = bad_documents; bad->parser; bad++) {
    if(!raptor_world_is_parser_name(world, bad->parser))
      continue;
    failures += check_bad(label, world, log, other, bad, 0);
    failures += check_bad(label, world, log, other, bad, 7);
  }

  memset(log, 0, sizeof(*log));
  if(parse(world, "rdfxml", good_rdfxml, 0, &errors) || errors ||
     log->messages) {
    fprintf(stderr, "%s: good document gave %d messages, last '%s'\n", label,
            log->messages, log->last);
    failures++;
  }
  return failures;
}


static int
test_one_world(int structured)
{
  world_log log;
  raptor_world *world = open_world(&log, structured);
  int failures;

  if(!world)
    return 1;
  failures = check_world(structured ? "one world" :
                         "one world, no structured error handler",
                         world, &log, NULL);
  raptor_free_world(world);
  return failures;
}

/* Two worlds that are open together, and then the one that is left when
 * the first or the second of them to be opened is freed */
static int
test_two_worlds(int free_first)
{
  world_log logs[2];
  raptor_world *worlds[2];
  int left = free_first ? 1 : 0;
  int failures = 0;

  worlds[0] = open_world(&logs[0], 1);
  worlds[1] = open_world(&logs[1], 1);
  if(worlds[0] && worlds[1]) {
    failures += check_world("first of two worlds", worlds[0], &logs[0],
                            &logs[1]);
    failures += check_world("second of two worlds", worlds[1], &logs[1],
                            &logs[0]);
    raptor_free_world(worlds[!left]);
    worlds[!left] = NULL;
    failures += check_world(left ? "second world alone" : "first world alone",
                            worlds[left], &logs[left], &logs[!left]);
  } else
    failures++;

  if(worlds[1])
    raptor_free_world(worlds[1]);
  if(worlds[0])
    raptor_free_world(worlds[0]);
  /* Freeing the first world first puts back its handler last */
  xmlSetStructuredErrorFunc(NULL, NULL);
  xmlSetGenericErrorFunc(NULL, NULL);
  return failures;
}


/* The other parse that a statement handler of the first one makes */
typedef struct {
  raptor_world *world;
  world_log *log;
  world_log *other;
  int calls;
  int failures;
} inner_parse;

static void
inner_statement_handler(void *data, raptor_statement *statement)
{
  inner_parse *inner = (inner_parse*)data;

  (void)statement;
  inner->calls++;
  inner->failures += check_bad("inner parse", inner->world, inner->log,
                               inner->other, &bad_documents[0], 0);
}

/* A parse in one world made from inside a parse in another */
static int
test_nested_worlds(void)
{
  static const char doc[] =
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\"\n xmlns:ex=\"http://example.org/\">\n"
    "<rdf:Description rdf:about=\"http://example.org/s\" ex:p=\"v\"/>\n"
    "</rdf:Mismatch>\n";
  world_log outer_log;
  world_log inner_log;
  raptor_world *outer = open_world(&outer_log, 1);
  raptor_world *world = open_world(&inner_log, 1);
  raptor_parser *parser = NULL;
  raptor_uri *base = NULL;
  inner_parse inner;
  int failures = 1;

  if(outer && world) {
    parser = raptor_new_parser(outer, "rdfxml");
    base = raptor_new_uri(outer, (const unsigned char*)BASE_URI);
  }
  if(parser && base) {
    memset(&inner, 0, sizeof(inner));
    inner.world = world;
    inner.log = &inner_log;
    inner.other = &outer_log;
    raptor_parser_set_statement_handler(parser, &inner,
                                        inner_statement_handler);
    if(!raptor_parser_parse_start(parser, base) &&
       raptor_parser_parse_chunk(parser, (const unsigned char*)doc,
                                 sizeof(doc) - 1, 1) &&
       inner.calls == 1 && !inner.failures && inner_log.messages == 1 &&
       outer_log.messages == 1 && outer_log.located == 1)
      failures = 0;
    else
      fprintf(stderr, "nested worlds: %d inner parses, %d failed; outer world "
              "%d messages, %d located, last '%s'\n", inner.calls,
              inner.failures, outer_log.messages, outer_log.located,
              outer_log.last);
  }
  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  if(world)
    raptor_free_world(world);
  if(outer)
    raptor_free_world(outer);
  return failures;
}


/* The application parses with contexts of its own while a world is open.
 * The error can reach the log handler of the world, as Raptor sets the
 * handler of the process, but it has no location in a document of
 * Raptor.  The user data of the last context is one byte, which must not
 * be taken for anything else. */
static int
test_application_contexts(void)
{
  static const char doc[] = "<a>\n<b>\n</a>\n";
  world_log log;
  raptor_world *world = open_world(&log, 1);
  int failures = 0;
  int mode;

  if(!world)
    return 1;
  /* A parse by Raptor before these leaves a locator that could be used */
  failures += check_bad("before application parses", world, &log, NULL,
                        &bad_documents[0], 0);

  for(mode = 0; mode < 3; mode++) {
    char *user_data = (char*)xmlMalloc(1);
    xmlSAXHandler sax;
    xmlParserCtxtPtr xc;

    if(!user_data) {
      failures++;
      break;
    }
    *user_data = 'x';
    memset(&sax, 0, sizeof(sax));
    /* 1 is what a program with only SAX1 handlers sets */
    sax.initialized = mode == 1 ? 1 : XML_SAX2_MAGIC;
    memset(&log, 0, sizeof(log));
    xc = mode ?
      xmlCreatePushParserCtxt(&sax, user_data, doc, 4, "app.xml") :
      xmlCreatePushParserCtxt(NULL, NULL, doc, 4, "app.xml");
    if(xc) {
      xmlParseChunk(xc, doc + 4, (int)sizeof(doc) - 1 - 4, 1);
      if(xc->wellFormed || log.locators) {
        fprintf(stderr, "application context %d: well formed %d, %d messages, "
                "%d with a locator, last '%s'\n", mode, xc->wellFormed,
                log.messages, log.locators, log.last);
        failures++;
      }
      if(xc->myDoc)
        xmlFreeDoc(xc->myDoc);
      xc->myDoc = NULL;
      xmlFreeParserCtxt(xc);
    } else
      failures++;
    xmlFree(user_data);
  }

  failures += check_bad("after application parses", world, &log, NULL,
                        &bad_documents[0], 0);
  raptor_free_world(world);
  return failures;
}


static void *application_data;
static int application_errors;

static void
application_handler(void *data, error_ptr err)
{
  (void)err;
  application_data = data;
  application_errors++;
}

/* A handler that the application set for the process does not get the
 * errors of a parser, and is put back with its own data afterwards. */
static int
test_application_handler(int structured)
{
  static const char doc[] = "<a><b></a>";
  world_log log;
  raptor_world *world;
  xmlDocPtr xml;
  int marker = 0;
  int failures = 0;

  xmlSetStructuredErrorFunc(&marker,
                            (xmlStructuredErrorFunc)application_handler);
  application_errors = 0;
  world = open_world(&log, structured);
  if(world) {
    failures += check_bad("application handler", world, &log, NULL,
                          &bad_documents[0], 0);
    raptor_free_world(world);
  } else
    failures++;
  if(application_errors) {
    fprintf(stderr, "application handler was given %d errors of a parser\n",
            application_errors);
    failures++;
  }

  application_errors = 0;
  application_data = NULL;
  xml = xmlReadMemory(doc, (int)sizeof(doc) - 1, "app.xml", NULL, 0);
  if(xml)
    xmlFreeDoc(xml);
  if(!application_errors || application_data != &marker) {
    fprintf(stderr, "application handler was not put back with its data: "
            "%d errors, %s data\n", application_errors,
            application_data == &marker ? "right" : "wrong");
    failures++;
  }
  xmlSetStructuredErrorFunc(NULL, NULL);
  return failures;
}


int
main(void)
{
  int failures = 0;

  fprintf(stderr, "Built with libxml2 %s, running with %s\n",
          LIBXML_DOTTED_VERSION, xmlParserVersion);

  failures += test_one_world(1);
  failures += test_one_world(0);
  failures += test_two_worlds(0);
  failures += test_two_worlds(1);
  failures += test_nested_worlds();
  failures += test_application_contexts();
  failures += test_application_handler(1);
  failures += test_application_handler(0);

  xmlCleanupParser();

  if(failures)
    fprintf(stderr, "%d checks failed\n", failures);
  return failures ? 1 : 0;
}
