/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue182.c - SAX1 element callbacks and structured XML errors
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>

#include <libxml/parser.h>

#include "raptor2.h"

#define BASE "http://example.org/doc"
#define START "<rdf:Description" \
              " xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'" \
              " xmlns:ex='http://example.org/' rdf:about='http://example.org/s'>"
#define ENTITY "<!DOCTYPE rdf:Description [<!ENTITY p '<ex:p>value</ex:p>'>]>\n"

typedef struct {
  int statements;
  int messages;
  int located;
  int failed;
} result;

static void
log_handler(void *data, raptor_log_message *message)
{
  result *r = (result*)data;
  raptor_locator *loc = message->locator;

  r->messages++;
  if(loc && loc->line == 3 && loc->uri &&
     !strcmp((const char*)raptor_uri_as_string(loc->uri), BASE) &&
     message->text && strstr(message->text, "tag mismatch"))
    r->located++;
}


#if LIBXML_VERSION >= 21200
typedef const xmlError *error_ptr;
#else
typedef xmlErrorPtr error_ptr;
#endif

static int application_errors;
static void *application_data;

static void
application_handler(void *data, error_ptr err)
{
  (void)err;
  application_data = data;
  application_errors++;
}


static int
application_handler_installed(result *r)
{
#if LIBXML_VERSION >= 20704
  if(xmlStructuredErrorContext != r)
    return 0;
#endif
  return xmlStructuredError == application_handler;
}


/* The application can read XML of its own during a statement callback.
 * Only its errors should reach the handler it installed. */
static void
statement_handler(void *data, raptor_statement *statement)
{
  static const char doc[] = "<a></b>";
  result *r = (result*)data;
  xmlDocPtr xml;

  r->statements++;
  if(statement->object->type != RAPTOR_TERM_TYPE_LITERAL ||
     strcmp((const char*)statement->object->value.literal.string, "value"))
    r->failed = 1;

  if(application_errors)
    r->failed = 1;
  xml = xmlReadMemory(doc, (int)sizeof(doc) - 1, "app.xml", NULL, 0);
  if(xml)
    xmlFreeDoc(xml);
  if(!application_errors || application_data != r)
    r->failed = 1;
  application_errors = 0;
}


static int
check(raptor_parser *parser, raptor_uri *base, result *r, const char *label,
      const char *first, const char *last, int bad)
{
  int rc;

  memset(r, 0, sizeof(*r));
  application_errors = 0;
  if(raptor_parser_parse_start(parser, base) ||
     raptor_parser_parse_chunk(parser, (const unsigned char*)first,
                               strlen(first), 0) ||
     !application_handler_installed(r)) {
    fprintf(stderr, "%s: first chunk failed or changed the handler\n", label);
    return 1;
  }

  rc = raptor_parser_parse_chunk(parser, (const unsigned char*)last,
                                 strlen(last), 1);
  if(!!rc != bad || r->failed || r->statements != 1 ||
     r->messages != bad || r->located != bad || application_errors ||
     raptor_parser_get_error_count(parser) ||
     !application_handler_installed(r)) {
    fprintf(stderr, "%s: returned %d, %d statements, %d messages, %d located, "
            "%d application errors, callback failed %d\n", label, rc,
            r->statements, r->messages, r->located, application_errors,
            r->failed);
    return 1;
  }
  return 0;
}


int
main(void)
{
  raptor_world *world = raptor_new_world();
  raptor_parser *parser;
  raptor_uri *base;
  result r;
  int failures = 0;

  if(!world)
    return 1;
  raptor_world_set_flag(world, RAPTOR_WORLD_FLAG_LIBXML_STRUCTURED_ERROR_SAVE, 0);
  if(raptor_world_open(world)) {
    raptor_free_world(world);
    return 1;
  }
  raptor_world_set_log_handler(world, &r, log_handler);
  xmlSetStructuredErrorFunc(&r, application_handler);
  parser = raptor_new_parser(world, "rdfxml");
  base = raptor_new_uri(world, (const unsigned char*)BASE);
  if(parser && base) {
    raptor_parser_set_statement_handler(parser, &r, statement_handler);
    failures += check(parser, base, &r, "split property", START "<ex:p>value",
                      "</ex:p></rdf:Description>", 0);
    failures += check(parser, base, &r, "entity", ENTITY START,
                      "&p;</rdf:Description>", 0);
    failures += check(parser, base, &r, "split after entity", ENTITY START
                      "&p;\n", "</rdf:Description>", 0);
    failures += check(parser, base, &r, "after entity", ENTITY START,
                      "&p;\n</rdf:Mismatch>", 1);
  } else
    failures++;

  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  xmlSetStructuredErrorFunc(NULL, NULL);
  raptor_free_world(world);
  return failures ? 1 : 0;
}
