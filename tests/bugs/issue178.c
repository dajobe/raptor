/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue178.c - XML and HTML errors found by the GRDDL parser are given
 * to the world of that parser, with their location, or to none.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raptor2.h"

#define BASE_URI "http://example.org/doc"
#define SHEET_FILE "raptor_issue178.xsl"

/* The error in each stylesheet */
#define BAD_TEXT "tag mismatch"

/* Longer than one read of a file, so that it is parsed in chunks */
#define LONG_SHEET_LINES 5000

/* What the log handler of one world was given */
typedef struct {
  int messages;
  /* errors from libxml */
  int libxml;
  /* the error in the stylesheet, and those with the right location */
  int mismatches;
  int located;
  char last[256];
  /* where the error in the stylesheet is */
  const unsigned char *sheet_uri;
  int sheet_line;
} world_log;

static void
log_handler(void *data, raptor_log_message *message)
{
  world_log *log = (world_log*)data;
  raptor_locator *locator = message->locator;
  const char *text = message->text ? message->text : "";

  log->messages++;
  if(strstr(text, "parser error") || strstr(text, "encoding error"))
    log->libxml++;
  if(strstr(text, BAD_TEXT)) {
    log->mismatches++;
    if(locator && locator->uri && log->sheet_uri &&
       !strcmp((const char*)raptor_uri_as_string(locator->uri),
               (const char*)log->sheet_uri) &&
       locator->line == log->sheet_line)
      log->located++;
  }
  raptor_snprintf(log->last, sizeof(log->last), "line %d: %s",
                  locator ? locator->line : -2, text);
}

static raptor_world*
open_world(world_log *log, int structured)
{
  raptor_world *world = raptor_new_world();

  memset(log, 0, sizeof(*log));
  if(!world)
    return NULL;
  raptor_world_set_flag(world, RAPTOR_WORLD_FLAG_LIBXML_STRUCTURED_ERROR_SAVE,
                        structured);
  if(raptor_world_open(world)) {
    raptor_free_world(world);
    return NULL;
  }
  raptor_world_set_log_handler(world, log, log_handler);
  return world;
}

/* Returns non-0 if the parser could not be used.  A document that does
 * not parse is not a failure here. */
static int
parse(raptor_world *world, const char *doc, size_t len, int tag_soup)
{
  raptor_uri *base = raptor_new_uri(world, (const unsigned char*)BASE_URI);
  raptor_parser *parser = raptor_new_parser(world, "grddl");
  int rc = 1;

  if(base && parser &&
     !raptor_parser_set_option(parser, RAPTOR_OPTION_NO_NET, NULL, 1) &&
     !raptor_parser_set_option(parser, RAPTOR_OPTION_HTML_TAG_SOUP, NULL,
                               tag_soup) &&
     !raptor_parser_parse_start(parser, base)) {
    (void)raptor_parser_parse_chunk(parser, (const unsigned char*)doc, len, 1);
    rc = 0;
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return rc;
}


typedef struct {
  const char *label;
  const char *doc;
  size_t len;
} bad_document;

#define DOCUMENT(label, doc) { label, doc, sizeof(doc) - 1 }

static const bad_document bad_documents[] = {
  DOCUMENT("XML",
           "<?xml version='1.0'?>\n"
           "<a>\n"
           "<b></c>\n"
           "</a>\n"),
  DOCUMENT("HTML",
           "<html><head><title>t</title></head>\n"
           "<body>\n"
           "<p>text</b>\n"
           "<nosuch></i>\n"
           "</body></html>\n"),
  /* The first bytes name an encoding that libxml does not support, which
   * it can find before it parses anything */
  DOCUMENT("unsupported encoding", "\0\0<\0\0\0a\0\0\0/\0\0\0>\0"),
  { NULL, NULL, 0 }
};

/* GRDDL tries a document as XML and then as HTML, and hides the errors of
 * both.  They must not appear in the other world instead. */
static int
check_hidden(const char *label, raptor_world *world, world_log *log,
             world_log *other)
{
  const bad_document *bad;
  int failures = 0;

  for(bad = bad_documents; bad->label; bad++) {
    int tag_soup;

    for(tag_soup = 0; tag_soup < 2; tag_soup++) {
      int others = other ? other->messages : 0;

      memset(log, 0, sizeof(*log));
      if(parse(world, bad->doc, bad->len, tag_soup)) {
        fprintf(stderr, "%s: could not parse %s\n", label, bad->label);
        failures++;
        continue;
      }
      if(log->libxml || (other && other->messages != others)) {
        fprintf(stderr, "%s: %s, tag soup %d: %d errors of libxml, last '%s'; "
                "%d messages in the other world, last '%s'\n",
                label, bad->label, tag_soup, log->libxml, log->last,
                other ? other->messages - others : 0,
                other ? other->last : "");
        failures++;
      }
    }
  }
  return failures;
}


/* Write a stylesheet with an end tag that matches nothing after @lines
 * empty lines.  Returns the line of the error or 0 on failure. */
static int
write_sheet(int lines)
{
  FILE *fh = fopen(SHEET_FILE, "w");
  int i;
  int rc;

  if(!fh)
    return 0;
  fputs("<?xml version=\"1.0\"?>\n"
        "<xsl:stylesheet version=\"1.0\"\n"
        "  xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\">\n", fh);
  for(i = 0; i < lines; i++)
    fputc('\n', fh);
  fputs("<xsl:template match=\"/\">\n"
        "</xsl:stylesheet>\n", fh);
  rc = ferror(fh);
  if(fclose(fh) || rc)
    return 0;
  return lines + 5;
}

/* The errors in a stylesheet are not hidden: the one here must reach the
 * handler of @world, once and with its location, and not that of @other */
static int
check_sheet(const char *label, raptor_world *world, world_log *log,
            world_log *other, int lines)
{
  static const char format[] =
    "<html xmlns='http://www.w3.org/1999/xhtml'>\n"
    "<head profile='http://www.w3.org/2003/g/data-view'>\n"
    "<title>t</title><link rel='transformation' href='%s'/>\n"
    "</head><body><p>text</p></body></html>\n";
  int others = other ? other->messages : 0;
  unsigned char *uri = raptor_uri_filename_to_uri_string(SHEET_FILE);
  char *doc = NULL;
  size_t size;
  int failures = 1;

  memset(log, 0, sizeof(*log));
  log->sheet_line = write_sheet(lines);
  if(!uri || !log->sheet_line)
    goto tidy;

  size = sizeof(format) + strlen((const char*)uri);
  doc = (char*)malloc(size);
  if(!doc)
    goto tidy;
  raptor_snprintf(doc, size, format, (const char*)uri);

  log->sheet_uri = uri;
  if(parse(world, doc, strlen(doc), 1))
    goto tidy;
  log->sheet_uri = NULL;

  if(log->mismatches == 1 && log->located == 1 &&
     (!other || other->messages == others))
    failures = 0;

  tidy:
  if(failures)
    fprintf(stderr, "%s: stylesheet with an error in line %d: %d messages, "
            "%d of the error, %d located, last '%s'; "
            "%d messages in the other world, last '%s'\n",
            label, log->sheet_line, log->messages, log->mismatches,
            log->located, log->last, other ? other->messages - others : 0,
            other ? other->last : "");
  log->sheet_uri = NULL;
  if(doc)
    free(doc);
  if(uri)
    raptor_free_memory(uri);
  remove(SHEET_FILE);
  return failures;
}


static int
check_world(const char *label, raptor_world *world, world_log *log,
            world_log *other)
{
  return check_hidden(label, world, log, other) +
         check_sheet(label, world, log, other, 0) +
         check_sheet(label, world, log, other, LONG_SHEET_LINES);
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

static int
test_two_worlds(void)
{
  world_log logs[2];
  raptor_world *worlds[2];
  int failures = 0;

  worlds[0] = open_world(&logs[0], 1);
  worlds[1] = open_world(&logs[1], 1);
  if(worlds[0] && worlds[1]) {
    failures += check_world("first of two worlds", worlds[0], &logs[0],
                            &logs[1]);
    failures += check_world("second of two worlds", worlds[1], &logs[1],
                            &logs[0]);
  } else
    failures++;

  /* The last one opened is freed first, to put back its error handler */
  if(worlds[1])
    raptor_free_world(worlds[1]);
  if(worlds[0])
    raptor_free_world(worlds[0]);
  return failures;
}


int
main(void)
{
  int failures = 0;

  failures += test_two_worlds();
  failures += test_one_world(1);
  failures += test_one_world(0);

  if(failures)
    fprintf(stderr, "%d checks failed\n", failures);
  return failures ? 1 : 0;
}
