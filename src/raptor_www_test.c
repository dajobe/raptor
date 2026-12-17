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

  www->uri = raptor_new_uri(www->world, (const unsigned char*)"https://example.org/start");
  www->final_uri = raptor_new_uri(www->world, (const unsigned char*)"https://example.org/end");
  www->type = RAPTOR_MALLOC(char*, sizeof("text/turtle"));
  www->free_type = 1;
  if(!www->uri || !www->final_uri || !www->type)
    return 1;
  memcpy(www->type, "text/turtle", sizeof("text/turtle"));
  raptor_www_abort(www, "Testing reuse after abort");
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
static int
send_header(raptor_www* www, char* header)
{
  size_t len = strlen(header);
  return raptor_www_curl_header_callback(header, 1, len, www) != len;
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
      raptor_www* www = raptor_new_www(world);
      failed = test_fetch(world, NULL);
#ifdef RAPTOR_WWW_LIBCURL
      failed |= test_content_type(world);
#endif
      if(www) {
        failed |= test_reuse(www);
        raptor_free_www(www);
      } else
        failed = 1;
    }
  }
  raptor_free_world(world);
  return failed;
}
