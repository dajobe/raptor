/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * raptor_www_curl.c - Raptor WWW retrieval via libcurl
 *
 * Copyright (C) 2003-2008, David Beckett http://www.dajobe.org/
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

#ifdef RAPTOR_WWW_LIBCURL

#include <stdio.h>
#include <string.h>
#ifdef HAVE_STRINGS_H
#include <strings.h>
#endif
#include <stdarg.h>

/* Raptor includes */
#include "raptor2.h"
#include "raptor_internal.h"


static const char*
raptor_www_curl_effective_uri(raptor_www* www)
{
  char* uri = NULL;

  if(www->failed || www->final_uri ||
     curl_easy_getinfo(www->curl_handle, CURLINFO_EFFECTIVE_URL, &uri) != CURLE_OK)
    return NULL;
  return uri;
}


/* A NULL buffer marks transfer completion, including an empty response. */
size_t
raptor_www_curl_receive(raptor_www* www, const char* effective_uri,
                        const void* ptr, size_t size, size_t nmemb)
{
  size_t bytes = size * nmemb;

  if(www->failed || (ptr && !bytes))
    return 0;

  /* Content-Location identifies a representation (RFC 9110 section 8.7).
   * The retrieval URI after redirects supplies the base (RFC 3986 section 5.1.3).
   */
  if(!www->final_uri && effective_uri && *effective_uri) {
    www->final_uri = raptor_new_uri(www->world, (const unsigned char*)effective_uri);
    if(!www->final_uri) {
      /* The caller would resolve the content against the wrong base URI */
      raptor_www_no_memory(www);
      return 0;
    }
    if(www->final_uri_handler)
      www->final_uri_handler(www, www->final_uri_userdata, www->final_uri);
  }
  /* libcurl skips the bodies of redirects it follows. At the first body
   * bytes (or successful completion of an empty response), the collected
   * header belongs to the response being delivered.
   */
  if(!www->failed && !www->curl_content_type_reported) {
    www->curl_content_type_reported = 1;
    if(www->type && www->content_type)
      www->content_type(www, www->content_type_userdata, www->type);
  }
  if(!ptr || www->failed) /* Either handler may have aborted the fetch. */
    return 0;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  RAPTOR_DEBUG2("Got %zu bytes\n", bytes);
#endif

  if(www->write_bytes)
    www->write_bytes(www, www->write_bytes_userdata, ptr, size, nmemb);
  www->total_bytes += bytes;
  return bytes;
}


static size_t
raptor_www_curl_write_callback(void* ptr, size_t size, size_t nmemb, void* userdata)
{
  raptor_www* www = (raptor_www*)userdata;
  return raptor_www_curl_receive(www, raptor_www_curl_effective_uri(www),
                                 ptr, size, nmemb);
}


size_t
raptor_www_curl_header_callback(void* ptr, size_t size, size_t nmemb,
                                void *userdata)
{
  static const char content_type_field[] = "Content-Type:";
  const size_t field_len = sizeof(content_type_field) - 1;
  raptor_www* www = (raptor_www*)userdata;
  const unsigned char* start;
  size_t raw_len;
  size_t bytes;
  char* type_buffer;

  if(size && nmemb > ((size_t)-1) / size)
    return 0;
  bytes = size * nmemb;

  /* If WWW has been aborted, return nothing so that
   * libcurl will abort the transfer
   */
  if(www->failed)
    return 0;

  if(bytes >= 5 && !memcmp(ptr, "HTTP/", 5)) {
    /* A redirect, interim response or proxy can have its own headers. */
    if(www->type && www->free_type)
      RAPTOR_FREE(char*, www->type);
    www->type = NULL;
    www->free_type = 1;
    www->curl_headers_complete = 0;
    return bytes;
  }

  /* Trailers do not supply a Content-Type, even for an empty body. */
  if(www->curl_headers_complete)
    return bytes;
  if((bytes == 2 && !memcmp(ptr, "\r\n", 2)) ||
     (bytes == 1 && !memcmp(ptr, "\n", 1))) {
    www->curl_headers_complete = 1;
    return bytes;
  }

  if(bytes < field_len ||
     raptor_strncasecmp((const char*)ptr, content_type_field, field_len))
    return bytes;

  /* HTTP optional whitespace consists of spaces and horizontal tabs. */
  start = (const unsigned char*)ptr + field_len;
  raw_len = bytes - field_len;
  while(raw_len && (*start == ' ' || *start == '\t')) {
    start++;
    raw_len--;
  }
  while(raw_len &&
        (start[raw_len - 1] == '\r' || start[raw_len - 1] == '\n' ||
         start[raw_len - 1] == ' ' || start[raw_len - 1] == '\t'))
    raw_len--;

  type_buffer = RAPTOR_MALLOC(char*, raw_len + 1);
  if(!type_buffer) {
    raptor_www_no_memory(www);
    return 0;
  }
  memcpy(type_buffer, start, raw_len);
  type_buffer[raw_len] = '\0';
  if(www->type && www->free_type)
    RAPTOR_FREE(char*, www->type);
  www->type = type_buffer;
  www->free_type = 1;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  RAPTOR_DEBUG3("Got content type header '%s' (%zu bytes)\n",
                type_buffer, raw_len);
#endif
  return bytes;
}


/* Return non-0 on failure */
int
raptor_www_curl_init(raptor_www *www)
{
  CURLcode res;

#define curl_init_setopt_or_fail(h, k, v) do { \
    res = curl_easy_setopt(h, k, v); \
    if(res != CURLE_OK) \
      return 1; \
  } while(0)

  if(!www->curl_handle) {
    www->curl_handle = curl_easy_init();
    if(!www->curl_handle)
      return 1;
    www->curl_init_here = 1;
  }


#ifndef CURLOPT_WRITEDATA
#define CURLOPT_WRITEDATA CURLOPT_FILE
#endif

  /* send all data to this function  */
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_WRITEFUNCTION, 
                           raptor_www_curl_write_callback);
  /* ... using this data pointer */
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_WRITEDATA, www);


  /* send all headers to this function */
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_HEADERFUNCTION, 
                           raptor_www_curl_header_callback);
  /* ... using this data pointer */
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_WRITEHEADER, www);

  /* Make it follow Location: headers */
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_FOLLOWLOCATION, 1L);

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_VERBOSE, 1L);
#endif

  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_ERRORBUFFER,
                           www->error_buffer);

  /* Connection timeout in seconds */
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_CONNECTTIMEOUT,
                           (long)www->connection_timeout);
  curl_init_setopt_or_fail(www->curl_handle, CURLOPT_NOSIGNAL, 1L);

  return 0;
}


void
raptor_www_curl_free(raptor_www *www)
{
    /* only tidy up if we did all the work */
  if(www->curl_init_here && www->curl_handle) {
    curl_easy_cleanup(www->curl_handle);
    www->curl_handle = NULL;
  }
}


/* Append a header to the list.  If that fails the list is as it was, for
 * the caller to free.  Return non-0 on failure. */
static int
raptor_www_curl_add_header(raptor_www* www, struct curl_slist** slist_p,
                           const char* header)
{
  struct curl_slist* slist = curl_slist_append(*slist_p, header);

  if(!slist) {
    raptor_www_no_memory(www);
    return 1;
  }
  *slist_p = slist;
  return 0;
}


/* Record a result that is not CURLE_OK.  Return non-0 if the caller has an
 * error to report, or 0 if the operation failed for lack of memory. */
static int
raptor_www_curl_failed(raptor_www* www, CURLcode res)
{
  if(res == CURLE_OUT_OF_MEMORY)
    raptor_www_no_memory(www);
  www->failed = 1;
  return !www->no_memory;
}


int
raptor_www_curl_fetch(raptor_www *www) 
{
  CURLcode res = CURLE_OK;
  struct curl_slist *slist = NULL;

  www->curl_headers_complete = 0;
  www->curl_content_type_reported = 0;

  if(www->proxy) {
    res = curl_easy_setopt(www->curl_handle, CURLOPT_PROXY, www->proxy);
    if(res != CURLE_OK) {
      if(raptor_www_curl_failed(www, res))
        raptor_www_error(www, "Setting proxy to %s failed", www->proxy);
      return 1;
    }
  }

  if(www->user_agent) {
    res = curl_easy_setopt(www->curl_handle, CURLOPT_USERAGENT, www->user_agent);
    if(res != CURLE_OK) {
      if(raptor_www_curl_failed(www, res))
        raptor_www_error(www, "Setting user agent to %s failed", www->user_agent);
      return 1;
    }
  }

  /* Restrict which protocols a redirect may use, so a redirect cannot reach
   * file: or other non-web schemes.  Best-effort hardening: a failure here does
   * not abort the fetch (the FOLLOWLOCATION control below is what prevents an
   * unvetted redirect when a URI filter is installed).
   */
#ifdef LIBCURL_VERSION_NUM
#if LIBCURL_VERSION_NUM >= 0x075500
  (void)curl_easy_setopt(www->curl_handle, CURLOPT_REDIR_PROTOCOLS_STR,
                         "http,https,ftp,ftps");
#elif LIBCURL_VERSION_NUM >= 0x071304
  (void)curl_easy_setopt(www->curl_handle, CURLOPT_REDIR_PROTOCOLS,
                         (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS |
                                CURLPROTO_FTP | CURLPROTO_FTPS));
#endif
#endif

  /* A URI filter is applied only to the initial URL, so it cannot vet the
   * target of an HTTP redirect.  When a filter is installed, do not follow
   * redirects automatically (fail closed) to avoid an allowlist/SSRF bypass;
   * otherwise keep the default of following them.
   */
  res = curl_easy_setopt(www->curl_handle, CURLOPT_FOLLOWLOCATION,
                         www->uri_filter ? 0L : 1L);
  if(res != CURLE_OK) {
    if(raptor_www_curl_failed(www, res))
      raptor_www_error(www, "Setting redirect handling failed");
    return 1;
  }

  if(www->http_accept &&
     raptor_www_curl_add_header(www, &slist, www->http_accept))
    goto cleanup;

  /* ALWAYS disable curl default "Pragma: no-cache" */
  if(raptor_www_curl_add_header(www, &slist, "Pragma:"))
    goto cleanup;
  if(www->cache_control &&
     raptor_www_curl_add_header(www, &slist, www->cache_control))
    goto cleanup;

  res = curl_easy_setopt(www->curl_handle, CURLOPT_HTTPHEADER, slist);
  if(res != CURLE_OK) {
    if(raptor_www_curl_failed(www, res))
      raptor_www_error(www, "Setting request http headers failed");
    goto cleanup;
  }

  /* specify URL to get */
  res = curl_easy_setopt(www->curl_handle, CURLOPT_URL,
                         raptor_uri_as_string(www->uri));
  if(res != CURLE_OK) {
    if(raptor_www_curl_failed(www, res))
      raptor_www_error(www, "Setting request URL failed");
    goto cleanup;
  }

  res = curl_easy_perform(www->curl_handle);
  if(res != CURLE_OK) {
    /* A callback that ran out of memory made curl stop with its own error */
    if(raptor_www_curl_failed(www, res))
      raptor_www_error(www, "Resolving URI failed: %s", www->error_buffer);
  } else {
    long lstatus;

#ifndef CURLINFO_RESPONSE_CODE
#define CURLINFO_RESPONSE_CODE CURLINFO_HTTP_CODE
#endif

    /* Requires pointer to a long */
    if(curl_easy_getinfo(www->curl_handle, CURLINFO_RESPONSE_CODE, &lstatus) == CURLE_OK)
      /* CURL status code will always fit in an int */
      www->status_code = RAPTOR_GOOD_CAST(int, lstatus);

    /* An empty response may never invoke the write callback. */
    raptor_www_curl_receive(www, raptor_www_curl_effective_uri(www), NULL, 0, 0);
  }

cleanup:
  if(slist) {
    /* A connection given by the caller outlives the list */
    (void)curl_easy_setopt(www->curl_handle, CURLOPT_HTTPHEADER, NULL);
    curl_slist_free_all(slist);
  }

  return www->failed;
}


int
raptor_www_curl_set_ssl_cert_options(raptor_www* www,
                                     const char* cert_filename,
                                     const char* cert_type,
                                     const char* cert_passphrase)
{
  CURLcode res;

  /* client certificate file name */
  if(cert_filename) {
    res = curl_easy_setopt(www->curl_handle, CURLOPT_SSLCERT, cert_filename);
    if(res != CURLE_OK) {
      www->ssl_config_failed = 1;
      if(raptor_www_curl_failed(www, res))
        raptor_www_error(www, "Setting request SSL cert filename to %s failed",
                         cert_filename);
      return 1;
    }
  }
  
  /* curl default is "PEM" */
  if(cert_type) {
    res = curl_easy_setopt(www->curl_handle, CURLOPT_SSLCERTTYPE, cert_type);
    if(res != CURLE_OK) {
      www->ssl_config_failed = 1;
      if(raptor_www_curl_failed(www, res))
        raptor_www_error(www, "Setting request SSL cert type to %s failed",
                         cert_type);
      return 1;
    }
  }
  
  /* passphrase */
  /* Removed in 7.16.4 */
#if LIBCURL_VERSION_NUM < 0x071004
#define CURLOPT_KEYPASSWD CURLOPT_SSLKEYPASSWD
#endif
  if(cert_passphrase) {
    res = curl_easy_setopt(www->curl_handle, CURLOPT_KEYPASSWD, cert_passphrase);
    if(res != CURLE_OK) {
      www->ssl_config_failed = 1;
      if(raptor_www_curl_failed(www, res))
        raptor_www_error(www, "Setting request SSL cert pass phrase failed");
      return 1;
    }
  }

  return 0;
}


int
raptor_www_curl_set_ssl_verify_options(raptor_www* www, int verify_peer,
                                       int verify_host)
{
  CURLcode res;

  if(verify_peer)
    verify_peer = 1;
  res = curl_easy_setopt(www->curl_handle, CURLOPT_SSL_VERIFYPEER, (long)verify_peer);
  if(res != CURLE_OK) {
    www->ssl_config_failed = 1;
    if(raptor_www_curl_failed(www, res))
      raptor_www_error(www, "Setting request SSL verify peer flag %d failed",
                       verify_peer);
    return 1;
  }

  /* curl 7.28.1 removed the value 1 from being legal:
   * http://daniel.haxx.se/blog/2012/10/25/libcurl-claimed-to-be-dangerous/
   *
   * CURL GIT commit da82f59b697310229ccdf66104d5d65a44dfab98
   * Sat Oct 27 12:31:39 2012 +0200
   *
   * Legal values are:
   * 0 to disable host verifying
   * 2 (default) to enable host verifyinging
   */
  if(verify_host)
    verify_host = 2;
  res = curl_easy_setopt(www->curl_handle, CURLOPT_SSL_VERIFYHOST, (long)verify_host);
  if(res != CURLE_OK) {
    www->ssl_config_failed = 1;
    if(raptor_www_curl_failed(www, res))
      raptor_www_error(www, "Setting request SSL verify host flag %d failed",
                       verify_host);
    return 1;
  }

  return 0;
}


#endif /* RAPTOR_WWW_LIBCURL */
