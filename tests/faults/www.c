/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * www.c - Fault injection tests of WWW retrieval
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

/*
 * Regression tests for https://github.com/dajobe/raptor/issues/177
 *
 * None of these uses the network.  The HTTP tests give libcurl one end of
 * a socket pair that already holds the response, so that libcurl itself
 * makes the callbacks and handles what they return.
 */

#include "faults.h"

#include "raptor_internal.h"

#ifdef RAPTOR_WWW_LIBCURL
/* CURL_SOCKOPT_ALREADY_CONNECTED is in libcurl 7.21.5 and newer */
#if LIBCURL_VERSION_NUM >= 0x071505
#define TEST_TRANSFER 1
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#endif

#define CONTENT_FILE "raptor_faults_www.tmp"

/* Longer than the blocks that content is delivered in, both of files and
 * by libcurl, so that a fetch which loses one block still has others */
#define CONTENT_LINES 1000
static const char content_line[] =
  "<http://example.org/s> <http://example.org/p> \"o\" .\n";
#define CONTENT_LENGTH (CONTENT_LINES * (sizeof(content_line) - 1))

#define MAX_SWEEP 20000


static char*
new_content(void)
{
  char* content = (char*)malloc(CONTENT_LENGTH + 1);
  int i;

  if(content)
    for(i = 0; i < CONTENT_LINES; i++)
      memcpy(content + i * (sizeof(content_line) - 1), content_line,
             sizeof(content_line));
  return content;
}

/* Write the content to a file.  Returns its URI, or NULL on failure */
static raptor_uri*
new_content_file(raptor_world* world, const char* content)
{
  FILE* file = fopen(CONTENT_FILE, "wb");
  unsigned char* string;
  raptor_uri* uri = NULL;
  int failed;

  if(!file)
    return NULL;
  failed = fwrite(content, 1, CONTENT_LENGTH, file) != CONTENT_LENGTH;
  if(fclose(file) || failed)
    return NULL;
  string = raptor_uri_filename_to_uri_string(CONTENT_FILE);
  if(string) {
    uri = raptor_new_uri(world, string);
    raptor_free_memory(string);
  }
  return uri;
}

/* Give a WWW object every request setting.  Returns non-0 on failure */
static int
set_request(raptor_www* www)
{
  return raptor_www_set_user_agent2(www, "faults/1.0", 0) ||
         raptor_www_set_http_accept2(www, "text/plain", 0) ||
         raptor_www_set_http_cache_control(www, "no-cache");
}

/* Whether a fetch to a string gave the wrong result: all of the content
 * and no error, or no content at all and no message about the failure */
static int
check_string(int rc, const char* content, const void* string, size_t length)
{
  if(logs || !!rc != injected)
    return 1;
  if(injected)
    return string != NULL || length != 0;
  return !string || length != CONTENT_LENGTH ||
         memcmp(string, content, CONTENT_LENGTH);
}


/* Fail each allocation of making a WWW object, setting it up and fetching
 * a file in turn.  The URI is a good one, so nothing may be logged. */
static int
test_file(raptor_world* world)
{
  char* content = new_content();
  raptor_uri* uri = content ? new_content_file(world, content) : NULL;
  int failed = !uri;
  int index;

  for(index = 1; !failed; index++) {
    void* string = NULL;
    size_t length = 0;
    raptor_www* www;
    int rc;

    reset_faults();
    remaining = index;
    www = raptor_new_www(world);
    rc = !www || set_request(www) ||
         raptor_www_set_proxy2(www, "http://127.0.0.1:1/", 0) ||
         raptor_www_fetch_to_string(www, uri, &string, &length, NULL);
    remaining = 0;
    failed = check_string(rc, content, string, length) ||
             (!injected && index == 1) || index > MAX_SWEEP;
    if(failed)
      fprintf(stderr, "File fetch allocation %d returned %d logs %d: %s\n",
              index, rc, logs, log_text);
    if(string)
      raptor_free_memory(string);

    /* The same object can fetch once there is memory again */
    if(!failed && injected && www) {
      injected = 0;
      string = NULL;
      rc = raptor_www_fetch_to_string(www, uri, &string, &length, NULL);
      failed = check_string(rc, content, string, length);
      if(failed)
        fprintf(stderr, "File fetch retry after allocation %d failed\n",
                index);
      if(string)
        raptor_free_memory(string);
      injected = 1;
    }
    if(www)
      raptor_free_www(www);
    if(!injected)
      break;
  }
  if(uri)
    raptor_free_uri(uri);
  free(content);
  remove(CONTENT_FILE);
  return failed;
}


/* A file: URI that names no local file is still reported as such */
static int
test_bad_file_uri(raptor_world* world)
{
  static const char* const strings[] = {
    "file:///tmp/%zz", "file:///tmp/%00",
#ifndef WIN32
    "file://remote.example/etc/hosts",
#endif
  };
  size_t i;

  for(i = 0; i < sizeof(strings) / sizeof(strings[0]); i++) {
    raptor_uri* uri = raptor_new_uri(world, (const unsigned char*)strings[i]);
    raptor_www* www = raptor_new_www(world);
    int failed = 1;

    reset_faults();
    if(uri && www)
      failed = !raptor_www_fetch(www, uri) || logs != 1 ||
               strcmp(log_text, "Not a file: URI");
    if(failed)
      fprintf(stderr, "Bad URI %s made %d logs: %s\n", strings[i], logs,
              log_text);
    if(www)
      raptor_free_www(www);
    if(uri)
      raptor_free_uri(uri);
    if(failed)
      return 1;
  }
  return 0;
}


/* A setting that cannot be stored fails and leaves the one before it */
static int
test_settings(raptor_world* world)
{
  raptor_www* www = raptor_new_www(world);
  int failed = 1;
  int i;

  if(!www)
    return 1;
  if(set_request(www) || raptor_www_set_proxy2(www, "http://old/", 0))
    goto cleanup;
  for(i = 0; i < 4; i++) {
    int rc;

    injected = 0;
    remaining = 1;
    rc = i == 0 ? raptor_www_set_user_agent2(www, "new", 0) :
         i == 1 ? raptor_www_set_http_accept2(www, "new", 0) :
         i == 2 ? raptor_www_set_http_cache_control(www, "new") :
                  raptor_www_set_proxy2(www, "new", 0);
    remaining = 0;
    if(!rc || !injected || logs) {
      fprintf(stderr, "Setting %d did not fail\n", i);
      goto cleanup;
    }
  }
  failed = !www->user_agent || strcmp(www->user_agent, "faults/1.0") ||
           !www->http_accept || strcmp(www->http_accept, "Accept: text/plain") ||
           !www->cache_control ||
           strcmp(www->cache_control, "Cache-Control: no-cache") ||
           !www->proxy || strcmp(www->proxy, "http://old/");
  if(failed)
    fprintf(stderr, "A setting was lost\n");
  /* No value removes the header, for which nothing is allocated */
  if(raptor_www_set_http_cache_control(www, NULL) || www->cache_control)
    failed = 1;

cleanup:
  raptor_free_www(www);
  return failed;
}


/* Fail the allocations that a parser makes to set up a request.  It must
 * not go on without a header that it was to send. */
static int
test_parser_request(raptor_world* world)
{
  static const unsigned char doc[] = "<http://example.org/s> a <x:y> .\n";
  raptor_uri* uri;
  FILE* file;
  unsigned char* string;
  int failed = 1;
  int index;

  if(!raptor_world_is_parser_name(world, "turtle"))
    return 0;
  file = fopen(CONTENT_FILE, "wb");
  if(!file)
    return 1;
  fputs((const char*)doc, file);
  if(fclose(file))
    return 1;
  string = raptor_uri_filename_to_uri_string(CONTENT_FILE);
  uri = string ? raptor_new_uri(world, string) : NULL;
  if(string)
    raptor_free_memory(string);
  if(!uri)
    return 1;

  for(index = 1; index <= MAX_SWEEP; index++) {
    raptor_parser* parser = raptor_new_parser(world, "turtle");
    int count = 0;
    int rc;

    if(!parser)
      break;
    if(raptor_parser_set_option(parser, RAPTOR_OPTION_WWW_HTTP_CACHE_CONTROL,
                                "no-cache", 0) ||
       raptor_parser_set_option(parser, RAPTOR_OPTION_WWW_HTTP_USER_AGENT,
                                "faults/1.0", 0)) {
      raptor_free_parser(parser);
      break;
    }
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    reset_faults();
    remaining = index;
    rc = raptor_parser_parse_uri(parser, uri, NULL);
    remaining = 0;
    raptor_free_parser(parser);
    if(logs || !!rc != injected || (!injected && (index == 1 || count != 1))) {
      fprintf(stderr, "Parser request allocation %d returned %d logs %d "
              "statements %d: %s\n", index, rc, logs, count, log_text);
      break;
    }
    if(!injected) {
      failed = 0;
      break;
    }
  }
  raptor_free_uri(uri);
  remove(CONTENT_FILE);
  return failed;
}


#ifdef RAPTOR_WWW_LIBCURL

/* Fail each step of setting up a request.  None of these gets as far as
 * the transfer, and none may lose the list of headers. */
static int
test_curl_request(raptor_world* world)
{
  static const int options[] = {
    CURLOPT_PROXY, CURLOPT_USERAGENT, CURLOPT_FOLLOWLOCATION,
    CURLOPT_HTTPHEADER, CURLOPT_URL
  };
  const int count = (int)(sizeof(options) / sizeof(options[0]));
  raptor_uri* uri = raptor_new_uri(world,
                                   (const unsigned char*)"http://127.0.0.1:1/");
  int failed = !uri;
  int i;

  /* First the three headers, then each option without memory and last
   * each option refused for another reason, which is reported */
  for(i = 0; !failed && i < 3 + 2 * count; i++) {
    int refused = i >= 3 + count;
    raptor_www* www = raptor_new_www(world);
    int rc;

    if(!www || set_request(www) ||
       raptor_www_set_proxy2(www, "http://127.0.0.1:1/", 0)) {
      if(www)
        raptor_free_www(www);
      failed = 1;
      break;
    }
    reset_faults();
    if(i < 3)
      armed.curl_header = i + 1;
    else {
      armed.curl_option = options[(i - 3) % count];
      armed.curl_result = refused ? CURLE_UNKNOWN_OPTION :
                                    CURLE_OUT_OF_MEMORY;
    }
    rc = raptor_www_fetch(www, uri);
    failed = !injected || !rc || logs != refused;
    if(failed)
      fprintf(stderr, "Curl request fault %d returned %d logs %d: %s\n",
              i, rc, logs, log_text);
    raptor_free_www(www);
  }
  if(uri)
    raptor_free_uri(uri);
  return failed;
}


/* The SSL options are set outside of a fetch */
static int
test_curl_ssl(raptor_world* world)
{
  static const int options[] = {
    CURLOPT_SSLCERT, CURLOPT_SSLCERTTYPE, CURLOPT_KEYPASSWD,
    CURLOPT_SSL_VERIFYPEER, CURLOPT_SSL_VERIFYHOST
  };
  size_t i;

  for(i = 0; i < 2 * sizeof(options) / sizeof(options[0]); i++) {
    int refused = (int)(i & 1);
    raptor_www* www = raptor_new_www(world);
    int rc;

    if(!www)
      return 1;
    reset_faults();
    armed.curl_option = options[i / 2];
    armed.curl_result = refused ? CURLE_UNKNOWN_OPTION : CURLE_OUT_OF_MEMORY;
    if(i / 2 < 3)
      rc = raptor_www_set_ssl_cert_options(www, "cert", "PEM", "phrase");
    else
      rc = raptor_www_set_ssl_verify_options(www, 1, 1);
    raptor_free_www(www);
    if(!injected || !rc || logs != refused) {
      fprintf(stderr, "Curl SSL fault %d returned %d logs %d: %s\n",
              (int)i, rc, logs, log_text);
      return 1;
    }
  }
  return 0;
}

#endif


#ifdef TEST_TRANSFER

typedef struct {
  const char* response;
  size_t length;
  int peer;             /* The end of the socket pair that is not libcurl's */
} transfer;

/* Give libcurl a socket from which it can read the whole response */
static curl_socket_t
open_transfer(void* data, curlsocktype purpose, struct curl_sockaddr* address)
{
  transfer* t = (transfer*)data;
  int fds[2];
  size_t sent = 0;

  /* One transfer makes one connection */
  if(t->peer >= 0 || socketpair(AF_UNIX, SOCK_STREAM, 0, fds))
    return CURL_SOCKET_BAD;
  while(sent < t->length) {
    ssize_t n = send(fds[1], t->response + sent, t->length - sent,
                     MSG_DONTWAIT);
    if(n <= 0) {
      close(fds[0]);
      close(fds[1]);
      return CURL_SOCKET_BAD;
    }
    sent += (size_t)n;
  }
  shutdown(fds[1], SHUT_WR);
  t->peer = fds[1];
  return fds[0];
}

static int
connect_transfer(void* data, curl_socket_t socket, curlsocktype purpose)
{
  return CURL_SOCKOPT_ALREADY_CONNECTED;
}

static int
set_transfer(CURL* curl, transfer* t)
{
  t->peer = -1;
  return curl_easy_setopt(curl, CURLOPT_NOPROXY, "*") != CURLE_OK ||
         curl_easy_setopt(curl, CURLOPT_OPENSOCKETFUNCTION,
                          open_transfer) != CURLE_OK ||
         curl_easy_setopt(curl, CURLOPT_OPENSOCKETDATA, t) != CURLE_OK ||
         curl_easy_setopt(curl, CURLOPT_SOCKOPTFUNCTION,
                          connect_transfer) != CURLE_OK;
}

static void
end_transfer(transfer* t)
{
  if(t->peer >= 0)
    close(t->peer);
  t->peer = -1;
}

static char*
new_response(const char* body, size_t body_length, size_t* length_p)
{
  char* response = (char*)malloc(200 + body_length);
  int n;

  if(!response)
    return NULL;
  n = sprintf(response, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
              "Content-Length: %lu\r\nConnection: close\r\n\r\n",
              (unsigned long)body_length);
  memcpy(response + n, body, body_length);
  *length_p = (size_t)n + body_length;
  return response;
}


/* Fail each allocation of an HTTP fetch in turn: those before the
 * transfer, and those in the callbacks that libcurl makes for the content
 * type, the final URI and the content.  An empty body has its final URI
 * stored after the transfer has succeeded.  The connection belongs to the
 * test, which also checks that a retry on it works. */
static int
sweep_transfer(raptor_world* world, const char* content, size_t body_length)
{
  static const unsigned char uri_string[] = "http://127.0.0.1/data";
  transfer t = { NULL, 0, -1 };
  char* response = new_response(content, body_length, &t.length);
  raptor_uri* uri = raptor_new_uri(world, uri_string);
  int failed = !response || !uri;
  int index;

  t.response = response;
  for(index = 1; !failed; index++) {
    CURL* curl = curl_easy_init();
    int attempt;
    int reached = 0;

    if(!curl)
      failed = 1;
    for(attempt = 0; !failed && attempt < 2; attempt++) {
      void* string = NULL;
      size_t length = 0;
      raptor_www* www;
      int rc;

      if(set_transfer(curl, &t)) {
        failed = 1;
        break;
      }
      reset_faults();
      remaining = attempt ? 0 : index;
      www = raptor_new_www_with_connection(world, curl);
      rc = !www || set_request(www) ||
           raptor_www_fetch_to_string(www, uri, &string, &length, NULL);
      remaining = 0;
      failed = logs || !!rc != injected ||
               (injected ? (string != NULL || length != 0) :
                (!string || length != body_length ||
                 memcmp(string, content, body_length) ||
                 !www->type || strcmp(www->type, "text/plain") ||
                 !www->final_uri || !raptor_uri_equals(www->final_uri, uri)));
      if(!attempt) {
        reached = injected;
        failed |= (!injected && index == 1) || index > MAX_SWEEP;
      }
      if(failed)
        fprintf(stderr, "Transfer of %lu allocation %d attempt %d "
                "returned %d logs %d: %s\n", (unsigned long)body_length,
                index, attempt, rc, logs, log_text);
      if(string)
        raptor_free_memory(string);
      if(www)
        raptor_free_www(www);
      end_transfer(&t);
    }
    if(curl)
      curl_easy_cleanup(curl);
    if(!reached)
      break;
  }
  if(uri)
    raptor_free_uri(uri);
  free(response);
  return failed;
}

static int
test_curl_transfer(raptor_world* world)
{
  char* content = new_content();
  int failed = !content ||
               sweep_transfer(world, content, CONTENT_LENGTH) ||
               sweep_transfer(world, content, 0);

  free(content);
  return failed;
}


static void
abort_write_bytes(raptor_www* www, void* data, const void* ptr, size_t size,
                  size_t nmemb)
{
  (*(int*)data)++;
  raptor_www_abort(www, "Testing abort");
}

/* What is not an allocation failure is reported as before: a server that
 * sends no response, and a handler that aborts a transfer which has more
 * to deliver.  The abort reaches the caller and ends the transfer. */
static int
test_curl_errors(raptor_world* world)
{
  static const char prefix[] = "Resolving URI failed: ";
  char* content = new_content();
  size_t length = 0;
  char* response = content ? new_response(content, CONTENT_LENGTH, &length) :
                             NULL;
  raptor_uri* uri = raptor_new_uri(world,
                                   (const unsigned char*)"http://127.0.0.1/");
  int failed = !response || !uri;
  int mode;

  for(mode = 0; !failed && mode < 2; mode++) {
    transfer t = { NULL, 0, -1 };
    raptor_www* www = raptor_new_www(world);
    int calls = 0;
    int rc;

    if(!www || set_transfer((CURL*)raptor_www_get_connection(www), &t)) {
      if(www)
        raptor_free_www(www);
      failed = 1;
      break;
    }
    t.response = response;
    t.length = mode ? length : 0;
    raptor_www_set_write_bytes_handler(www, abort_write_bytes, &calls);
    reset_faults();
    rc = raptor_www_fetch(www, uri);
    failed = !rc || logs != 1 || calls != mode ||
             strncmp(log_text, prefix, sizeof(prefix) - 1);
    if(failed)
      fprintf(stderr, "Transfer error %d returned %d calls %d logs %d: %s\n",
              mode, rc, calls, logs, log_text);
    raptor_free_www(www);
    end_transfer(&t);
  }
  if(uri)
    raptor_free_uri(uri);
  free(response);
  free(content);
  return failed;
}

#endif


const fault_test tests_www[] = {
  { "file", test_file },
  { "bad-file-uri", test_bad_file_uri },
  { "settings", test_settings },
  { "parser-request", test_parser_request },
#ifdef RAPTOR_WWW_LIBCURL
  { "curl-request", test_curl_request },
  { "curl-ssl", test_curl_ssl },
#endif
#ifdef TEST_TRANSFER
  { "curl-transfer", test_curl_transfer },
  { "curl-errors", test_curl_errors },
#endif
  TEST_END
};
