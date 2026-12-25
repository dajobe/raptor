/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * raptor_www_test.c - Raptor WWW retrieval test code
 *
 * Copyright (C) 2003-2006, David Beckett http://www.dajobe.org/
 * Copyright (C) 2003-2004, University of Bristol, UK http://www.bristol.ac.uk/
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
 * 
 */


#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* Raptor includes */
#include "raptor2.h"
#include "raptor_internal.h"


static raptor_uri*
fixture_uri(raptor_world* world, const char* filename)
{
  unsigned char* path = raptor_uri_filename_to_uri_string(filename);
  raptor_uri* uri;

  if(!path)
    return NULL;
  uri = raptor_new_uri(world, path);
  raptor_free_memory(path);
  return uri;
}


static void
write_content_type(raptor_www* www,
                   void *userdata, const char *content_type) 
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1    
  fprintf((FILE*)userdata, "Content Type: %s\n", content_type);
#endif
}


static int
test_fetch(raptor_world* world, const char* uri_string)
{
  raptor_uri* uri;
  raptor_www* www;
  void* data = NULL;
  size_t length = 0;
  int failed = 1;

  if(uri_string)
    uri = raptor_new_uri(world, (const unsigned char*)uri_string);
  else
    uri = fixture_uri(world, RAPTOR_TEST_DIR "/ntriples-2013/LITERAL.nt");
  if(!uri)
    return 1;
  www = raptor_new_www(world);
  if(www) {
    raptor_www_set_content_type_handler(www, write_content_type, stderr);
    raptor_www_set_user_agent2(www, "raptor_www_test/0.1", 0);
    failed = raptor_www_fetch_to_string(www, uri, &data, &length, malloc);
    if(failed)
      fprintf(stderr, "WWW fetch failed for %s\n", raptor_uri_as_string(uri));
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1
    else
      fprintf(stderr, "HTTP response status %d, received %zu bytes\n",
              www->status_code, length);
#endif
    free(data);
    raptor_free_www(www);
  }
  raptor_free_uri(uri);
  return failed;
}


/* With no body bytes the parser must still start with the retrieval URI. */
static int
test_empty_document(raptor_world* world)
{
  raptor_uri* uri;
  raptor_parser* parser;
  int failed;

  if(!raptor_world_is_parser_name(world, "turtle"))
    return 0;
  uri = fixture_uri(world, RAPTOR_TEST_DIR "/turtle-2013/turtle-syntax-file-01.ttl");
  if(!uri)
    return 1;
  parser = raptor_new_parser(world, "turtle");
  failed = !parser || raptor_parser_parse_uri(parser, uri, NULL);
  if(failed)
    fprintf(stderr, "Failed to parse empty Turtle document without explicit base\n");
  if(parser)
    raptor_free_parser(parser);
  raptor_free_uri(uri);
  return failed;
}


static int
reject_uri(void* userdata, raptor_uri* uri)
{
  raptor_www* www = (raptor_www*)userdata;
  (void)uri;
  if(www->failed || www->status_code || www->total_bytes || www->type ||
     www->final_uri)
    return 1;
  return 42;
}


/* A successful file fetch must discard previous response state, including
 * an abort.  A subsequent filter must see fresh state and retain its code.
 */
static int
test_reuse(raptor_www* www)
{
  raptor_uri* uri;
  void* data = NULL;
  size_t length = 0;
  int failed;

#ifndef RAPTOR_WWW_LIBCURL
  /* Curl tests reach this point after an aborted response. */
  www->uri = raptor_new_uri(www->world, (const unsigned char*)"https://example.org/start");
  www->final_uri = raptor_new_uri(www->world, (const unsigned char*)"https://example.org/end");
  www->type = RAPTOR_MALLOC(char*, sizeof("text/turtle"));
  www->free_type = 1;
  if(!www->uri || !www->final_uri || !www->type)
    return 1;
  memcpy(www->type, "text/turtle", sizeof("text/turtle"));
  raptor_www_abort(www, "Testing reuse after abort");
#endif
  uri = fixture_uri(www->world, RAPTOR_TEST_DIR "/ntriples-2013/LITERAL.nt");
  if(!uri)
    return 1;
  failed = raptor_www_fetch_to_string(www, uri, &data, &length, malloc) ||
           !length || length != www->total_bytes || www->type || www->final_uri;
  free(data);
  raptor_www_set_uri_filter(www, reject_uri, www);
  if(raptor_www_fetch(www, uri) != 42)
    failed = 1;
#ifdef RAPTOR_WWW_LIBCURL
  /* Simulate a rejected SSL option without depending on curl's option
   * limits.  Neither retry may reach the filter, which would return 42.
   */
  www->ssl_config_failed = 1;
  if(raptor_www_fetch(www, uri) != 1 || raptor_www_fetch(www, uri) != 1) {
    fprintf(stderr, "Fetch continued after SSL configuration failure\n");
    failed = 1;
  }
#endif
  raptor_free_uri(uri);
  return failed;
}


#ifdef RAPTOR_WWW_LIBCURL
#define EFFECTIVE "https://example.org/people/foaf"
#define EXPLICIT "https://example.org/explicit/base"

typedef enum { IMPLICIT_BASE, EXPLICIT_BASE, EMPTY_BODY, ABORT_FETCH } test_case;

typedef struct {
  test_case mode;
  int callbacks;
  int statements;
  int failed;
} response_test;


static void
check_final_uri(raptor_www* www, void* userdata, raptor_uri* uri)
{
  response_test* test = (response_test*)userdata;
  test->callbacks++;
  if(!uri || strcmp((const char*)raptor_uri_as_string(uri), EFFECTIVE))
    test->failed = 1;
  if(test->mode == ABORT_FETCH)
    raptor_www_abort(www, "Testing abort from final URI handler");
}


static void
check_statement(void* userdata, raptor_statement* statement)
{
  response_test* test = (response_test*)userdata;
  int explicit_base = test->mode == EXPLICIT_BASE;
  const char* subject = explicit_base ? EXPLICIT : EFFECTIVE;
  const char* object = explicit_base ? "https://example.org/explicit/friend" :
                                       "https://example.org/people/friend";
  test->statements++;
  if(statement->subject->type != RAPTOR_TERM_TYPE_URI ||
     statement->object->type != RAPTOR_TERM_TYPE_URI ||
     strcmp((const char*)raptor_uri_as_string(statement->subject->value.uri), subject) ||
     strcmp((const char*)raptor_uri_as_string(statement->object->value.uri), object))
    test->failed = 1;
}


static int
send_header(raptor_www* www, char* header)
{
  size_t len = strlen(header);
  return raptor_www_curl_header_callback(header, 1, len, www) != len;
}


static void
check_issue162_content_type(raptor_www* www, void* userdata, const char* type)
{
  const char** reported_type = (const char**)userdata;
  (void)www;
  *reported_type = type;
}


static int
test_issue162_content_type_whitespace(raptor_world* world)
{
  static const struct {
    const char* header;
    const char* expected;
  } cases[] = {
    { "Content-Type: text/turtle\r\n", "text/turtle" },
    { "Content-Type:text/turtle\r\n", "text/turtle" },
    { "Content-Type:\ttext/turtle\r\n", "text/turtle" },
    { "cOnTeNt-TyPe: \t text/turtle; charset=utf-8 \t \r\n",
      "text/turtle; charset=utf-8" },
    { "Content-Type:\t \r\n", "" },
    { "Content-Type-Options: nosniff\r\n", NULL },
    { "Content-Type : text/turtle\r\n", NULL }
  };
  size_t i;
  int failed = 0;

  for(i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    const char* reported_type = NULL;
    raptor_www* www = raptor_new_www(world);
    char header[80];
    size_t len = strlen(cases[i].header);

    if(!www)
      return 1;
    /* The callback receives a byte span without a terminating NUL. */
    memcpy(header, cases[i].header, len);
    raptor_www_set_content_type_handler(www, check_issue162_content_type,
                                       &reported_type);
    if(raptor_www_curl_header_callback(header, 1, len, www) != len ||
       reported_type ||
       raptor_www_curl_receive(www, NULL, NULL, 0, 0) ||
       reported_type != www->type ||
       (cases[i].expected ?
        !reported_type || strcmp(reported_type, cases[i].expected) :
        reported_type != NULL)) {
      fprintf(stderr, "Issue #162 Content-Type case %zu failed\n", i + 1);
      failed = 1;
    }
    raptor_free_www(www);
  }
  return failed;
}


static int
test_content_type(raptor_world* world)
{
  char borrowed[] = "text/plain";
  char header[] = "Content-Type: text/turtle\r\n";
  raptor_www* www = raptor_new_www(world);
  int failed;

  if(!www)
    return 1;
  www->type = borrowed;
  www->free_type = 0;
  failed = send_header(www, header) || !www->type || !www->free_type ||
           strcmp(www->type, "text/turtle");
  raptor_free_www(www);
  return failed;
}


/* Issue #123.  Supply the URL that curl would report after redirects.
 * The requested URI, redirect target and representation URI all differ.
 */
static int
test_response(raptor_world* world, test_case mode)
{
  char relative[] = "Content-Location: /other/foaf.ttl\r\n";
  char absolute[] = "Content-Location: https://example.org/other.ttl\r\n";
  char type[] = "Content-Type: text/turtle\r\n";
  char body[] = "<> <http://example.org/link> <friend> .\n";
  response_test test = { mode, 0, 0, 0 };
  raptor_parse_bytes_context ctx = { 0 };
  raptor_www* www = raptor_new_www(world);
  raptor_uri* final_uri = NULL;
  int failed = 1;

  if(!www)
    return 1;
  www->uri = raptor_new_uri(world, (const unsigned char*)"https://example.org/start");
  if(!www->uri)
    goto cleanup;
  raptor_www_set_final_uri_handler(www, check_final_uri, &test);
  if(send_header(www, mode == IMPLICIT_BASE ? relative : absolute) ||
     send_header(www, type) ||
     !www->type || strcmp(www->type, "text/turtle") ||
     www->final_uri || test.callbacks) {
    fprintf(stderr, "Unexpected URI or content type after response headers\n");
    goto cleanup;
  }

  if(mode != EMPTY_BODY) {
    size_t written;
    if(raptor_world_is_parser_name(world, "turtle")) {
      ctx.rdf_parser = raptor_new_parser(world, "turtle");
      if(!ctx.rdf_parser)
        goto cleanup;
      if(mode == EXPLICIT_BASE) {
        ctx.base_uri = raptor_new_uri(world, (const unsigned char*)EXPLICIT);
        if(!ctx.base_uri)
          goto cleanup;
      }
      raptor_parser_set_statement_handler(ctx.rdf_parser, &test, check_statement);
      raptor_www_set_write_bytes_handler(www, raptor_parser_parse_uri_write_bytes,
                                         &ctx);
    }
    written = raptor_www_curl_receive(www, EFFECTIVE, body, 1, strlen(body));
    if(mode == ABORT_FETCH) {
      if(written || !www->failed || www->total_bytes || ctx.started)
        goto cleanup;
    } else if(written != strlen(body) || www->failed)
      goto cleanup;
    else if(ctx.rdf_parser && (raptor_parser_parse_chunk(ctx.rdf_parser, NULL, 0, 1) ||
                               test.statements != 1))
      goto cleanup;
  }

  /* Completion reports the URI for an empty response, once per fetch. */
  raptor_www_curl_receive(www, EFFECTIVE, NULL, 0, 0);
  final_uri = raptor_www_get_final_uri(www);
  if(!final_uri || strcmp((const char*)raptor_uri_as_string(final_uri), EFFECTIVE) ||
     test.failed || test.callbacks != 1)
    goto cleanup;
  raptor_www_set_write_bytes_handler(www, NULL, NULL);
  failed = mode == ABORT_FETCH && test_reuse(www);

cleanup:
  if(failed)
    fprintf(stderr, "WWW response test %d failed\n", (int)mode);
  if(final_uri)
    raptor_free_uri(final_uri);
  if(ctx.final_uri)
    raptor_free_uri(ctx.final_uri);
  if(ctx.base_uri)
    raptor_free_uri(ctx.base_uri);
  if(ctx.rdf_parser)
    raptor_free_parser(ctx.rdf_parser);
  raptor_free_www(www);
  return failed;
}
#endif


int
main(int argc, char* argv[])
{
  raptor_world* world = raptor_new_world();
  int failed = 1;

  if(!world)
    return 1;
  if(!raptor_world_open(world)) {
    if(argc > 1)
      failed = test_fetch(world, argv[1]);
    else {
#ifndef RAPTOR_WWW_LIBCURL
      raptor_www* www = raptor_new_www(world);
#endif
      failed = test_fetch(world, NULL);
#ifdef RAPTOR_WWW_LIBCURL
      failed |= test_content_type(world);
      failed |= test_issue162_content_type_whitespace(world);
      failed |= test_response(world, IMPLICIT_BASE);
      failed |= test_response(world, EXPLICIT_BASE);
      failed |= test_response(world, EMPTY_BODY);
      failed |= test_response(world, ABORT_FETCH);
#else
      if(www) {
        failed |= test_reuse(www);
        raptor_free_www(www);
      } else
        failed = 1;
#endif
      failed |= test_empty_document(world);
    }
  }
  raptor_free_world(world);
  return failed;
}
