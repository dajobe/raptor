/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * inject.c - The faults that the fault injection tests arm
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

#include <stdarg.h>

#include <libxml/parser.h>
#ifdef RAPTOR_WWW_LIBCURL
#include <curl/curl.h>
#endif


/*
 * The linker redirects unresolved references in the linked objects from
 * foo to __wrap_foo.  A wrapper calls __real_foo to let a request through.
 * This covers calls from the static Raptor implementation, but cannot
 * intercept allocations internal to shared libraries such as libxml2.
 * Keep the wrapper lists in Makefile.am and CMakeLists.txt in sync.
 */


int remaining;
int injected;
int logs;
int located;
struct fault_triggers armed;
char log_text[160];
int late_logs;
int writes_remaining;
int grddl_setups;
int grddl_teardowns;


xmlParserCtxtPtr __real_xmlCreatePushParserCtxt(xmlSAXHandlerPtr, void*,
                                                const char*, int, const char*);
xmlParserCtxtPtr __wrap_xmlCreatePushParserCtxt(xmlSAXHandlerPtr, void*,
                                                const char*, int, const char*);
xmlNodePtr __real_xmlNewText(const xmlChar*);
xmlNodePtr __wrap_xmlNewText(const xmlChar*);
int __real_xmlParseChunk(xmlParserCtxtPtr, const char*, int, int);
int __wrap_xmlParseChunk(xmlParserCtxtPtr, const char*, int, int);
int __real_xmlParseCtxtExternalEntity(xmlParserCtxtPtr, const xmlChar*,
                                      const xmlChar*, xmlNodePtr*);
int __wrap_xmlParseCtxtExternalEntity(xmlParserCtxtPtr, const xmlChar*,
                                      const xmlChar*, xmlNodePtr*);
unsigned char* __real_raptor_namespace_format_as_xml(const raptor_namespace*, size_t*);
unsigned char* __wrap_raptor_namespace_format_as_xml(const raptor_namespace*, size_t*);

/* Whether a one-shot fault is armed.  Asking disarms it and records that
 * it was injected, so the wrapper that asks has to fail its call. */
static int
take(int* trigger)
{
  if(!*trigger)
    return 0;
  *trigger = 0;
  injected = 1;
  return 1;
}

xmlParserCtxtPtr
__wrap_xmlCreatePushParserCtxt(xmlSAXHandlerPtr sax, void* data,
                               const char* chunk, int size, const char* filename)
{
  if(take(&armed.context))
    return NULL;
  return __real_xmlCreatePushParserCtxt(sax, data, chunk, size, filename);
}

xmlNodePtr
__wrap_xmlNewText(const xmlChar* content)
{
  if(take(&armed.text))
    return NULL;
  return __real_xmlNewText(content);
}

int
__wrap_xmlParseChunk(xmlParserCtxtPtr context, const char* chunk, int size,
                     int terminate)
{
  if(take(&armed.chunk))
    return XML_ERR_NO_MEMORY;
  return __real_xmlParseChunk(context, chunk, size, terminate);
}

int
__wrap_xmlParseCtxtExternalEntity(xmlParserCtxtPtr context, const xmlChar* url,
                                  const xmlChar* id, xmlNodePtr* list)
{
  if(armed.entity == 1) {
    armed.entity = 0;
    injected = 1;
    if(list)
      *list = NULL;
    return XML_ERR_NO_MEMORY;
  }
  if(armed.entity) {
    int rc;
    armed.entity = 0;
    armed.xml_exact = sizeof(xmlNode);
    rc = __real_xmlParseCtxtExternalEntity(context, url, id, list);
    armed.xml_exact = 0;
    return rc;
  }
  return __real_xmlParseCtxtExternalEntity(context, url, id, list);
}

unsigned char*
__wrap_raptor_namespace_format_as_xml(const raptor_namespace* ns, size_t* length)
{
  if(take(&armed.format))
    return NULL;
  return __real_raptor_namespace_format_as_xml(ns, length);
}

static int fail_allocation(void);
void* __real_realloc(void*, size_t);
void* __wrap_realloc(void*, size_t);

#ifdef RAPTOR_PARSER_GRDDL
int __real_raptor_init_parser_grddl_common(raptor_world*);
int __wrap_raptor_init_parser_grddl_common(raptor_world*);
void __real_raptor_terminate_parser_grddl_common(raptor_world*);
void __wrap_raptor_terminate_parser_grddl_common(raptor_world*);

int
__wrap_raptor_init_parser_grddl_common(raptor_world* world)
{
  grddl_setups++;
  return __real_raptor_init_parser_grddl_common(world);
}

void
__wrap_raptor_terminate_parser_grddl_common(raptor_world* world)
{
  grddl_teardowns++;
  __real_raptor_terminate_parser_grddl_common(world);
}

/* libxslt allocates these with its own allocator, out of reach of the
 * malloc() wrapper.  The type is opaque here to keep libxslt's headers
 * out of the tests. */
void* __real_xsltNewSecurityPrefs(void);
void* __wrap_xsltNewSecurityPrefs(void);

void*
__wrap_xsltNewSecurityPrefs(void)
{
  if(take(&armed.prefs))
    return NULL;
  return __real_xsltNewSecurityPrefs();
}
#endif

#ifdef RAPTOR_WWW_LIBCURL
/* What libcurl allocates is out of reach of the malloc() wrapper too */
struct curl_slist* __real_curl_slist_append(struct curl_slist*, const char*);
struct curl_slist* __wrap_curl_slist_append(struct curl_slist*, const char*);
CURLcode __real_curl_easy_setopt(CURL*, CURLoption, ...);
CURLcode __wrap_curl_easy_setopt(CURL*, CURLoption, ...);

struct curl_slist*
__wrap_curl_slist_append(struct curl_slist* list, const char* value)
{
  if(armed.curl_header && !--armed.curl_header) {
    injected = 1;
    return NULL;
  }
  return __real_curl_slist_append(list, value);
}

/* Read callback arguments with their function pointer types. */
CURLcode
__wrap_curl_easy_setopt(CURL* handle, CURLoption option, ...)
{
  typedef size_t (*write_callback)(void*, size_t, size_t, void*);
  va_list arguments;
  CURLcode rc;

  if(armed.curl_option == (int)option && take(&armed.curl_option))
    return (CURLcode)armed.curl_result;

  va_start(arguments, option);
  if(option == CURLOPT_WRITEFUNCTION || option == CURLOPT_HEADERFUNCTION)
    rc = __real_curl_easy_setopt(handle, option, va_arg(arguments, write_callback));
#if LIBCURL_VERSION_NUM >= 0x071505
  else if(option == CURLOPT_OPENSOCKETFUNCTION)
    rc = __real_curl_easy_setopt(handle, option,
                                 va_arg(arguments, curl_opensocket_callback));
  else if(option == CURLOPT_SOCKOPTFUNCTION)
    rc = __real_curl_easy_setopt(handle, option,
                                 va_arg(arguments, curl_sockopt_callback));
#endif
  else if((int)option < CURLOPTTYPE_OBJECTPOINT)
    rc = __real_curl_easy_setopt(handle, option, va_arg(arguments, long));
  else if((int)option >= CURLOPTTYPE_OFF_T &&
          (int)option < CURLOPTTYPE_OFF_T + 10000)
    rc = __real_curl_easy_setopt(handle, option,
                                 va_arg(arguments, curl_off_t));
  else
    rc = __real_curl_easy_setopt(handle, option, va_arg(arguments, void*));
  va_end(arguments);
  return rc;
}
#endif

void*
__wrap_realloc(void* ptr, size_t size)
{
  if(take(&armed.resize))
    return NULL;
  return fail_allocation() ? NULL : __real_realloc(ptr, size);
}

raptor_namespace_stack* __real_raptor_new_namespaces(raptor_world*, int);
raptor_namespace_stack* __wrap_raptor_new_namespaces(raptor_world*, int);
int __wrap_raptor_term_print_as_ntriples(const raptor_term*, FILE*);

/* Debug term printing allocates a temporary stream unrelated to output. */
int
__wrap_raptor_term_print_as_ntriples(const raptor_term* term, FILE* stream)
{
  return 0;
}

raptor_namespace_stack*
__wrap_raptor_new_namespaces(raptor_world* world, int defaults)
{
  if(take(&armed.namespaces))
    return NULL;
  return __real_raptor_new_namespaces(world, defaults);
}

void* __real_malloc(size_t size);
void* __real_calloc(size_t count, size_t size);
unsigned char* __real_xmlStrdup(const unsigned char* value);
void* __wrap_malloc(size_t size);
void* __wrap_calloc(size_t count, size_t size);
unsigned char* __wrap_xmlStrdup(const unsigned char* value);

/* Decrement before testing so index 1 fails the first call.  Leaving the
 * counter at zero lets recovery and cleanup allocate normally. */
static int
fail_allocation(void)
{
  if(remaining && !--remaining) {
    injected = 1;
    return 1;
  }
  return 0;
}

void*
__wrap_malloc(size_t size)
{
  if(armed.token_size && size == armed.token_size) {
    armed.token_size = 0;
    injected = 1;
    if(!armed.abort_parser)
      return NULL;
    /* Stand in for an application that aborts the parse while the
     * scanner is making a token, which it then completes */
    raptor_parser_parse_abort(armed.abort_parser);
    armed.abort_parser = NULL;
  }
  return fail_allocation() ? NULL : __real_malloc(size);
}

void*
__wrap_calloc(size_t count, size_t size)
{
  return fail_allocation() ? NULL : __real_calloc(count, size);
}

unsigned char*
__wrap_xmlStrdup(const unsigned char* value)
{
  return fail_allocation() ? NULL : __real_xmlStrdup(value);
}

static int
fail_xml_allocation(size_t size)
{
  if(armed.xml_least && size >= armed.xml_least)
    armed.xml_least = 0;
  else if(armed.xml_exact && size == armed.xml_exact)
    armed.xml_exact = 0;
  else
    return 0;
  injected = 1;
  return 1;
}

/* The allocator that libxml had before it was hooked.  The hooks fail
 * an allocation or pass it on to these, so a block is always made and
 * freed by the same allocator, whichever that is, hooked or not. */
static xmlFreeFunc saved_free;
static xmlMallocFunc saved_malloc;
static xmlMallocFunc saved_atomic;
static xmlReallocFunc saved_realloc;
static xmlStrdupFunc saved_strdup;

static void*
xml_malloc(size_t size)
{
  return fail_xml_allocation(size) ? NULL : saved_malloc(size);
}

static void*
xml_atomic(size_t size)
{
  return fail_xml_allocation(size) ? NULL : saved_atomic(size);
}

static void*
xml_realloc(void* ptr, size_t size)
{
  return fail_xml_allocation(size) ? NULL : saved_realloc(ptr, size);
}

static char*
xml_strdup(const char* string)
{
  return fail_xml_allocation(strlen(string) + 1) ? NULL : saved_strdup(string);
}

static void
xml_free(void* ptr)
{
  saved_free(ptr);
}

int
hook_xml_allocator(int on)
{
  int rc;

  if(!on) {
    if(!saved_malloc)
      return 1;
    rc = xmlGcMemSetup(saved_free, saved_malloc, saved_atomic, saved_realloc,
                       saved_strdup);
    saved_malloc = NULL;
    return rc;
  }
  /* Hooked twice, the hooks would pass each allocation on to themselves */
  if(saved_malloc)
    return 1;
  if(xmlGcMemGet(&saved_free, &saved_malloc, &saved_atomic, &saved_realloc,
                 &saved_strdup)) {
    saved_malloc = NULL;
    return 1;
  }
  rc = xmlGcMemSetup(xml_free, xml_malloc, xml_atomic, xml_realloc,
                     xml_strdup);
  if(rc)
    saved_malloc = NULL;
  return rc;
}

/* Whether the allocations that libxml makes for itself reach the
 * wrappers.  They do when libxml is linked into the program as an
 * archive, since the linker then redirects its calls along with those
 * of the library.  A sweep would fail allocations inside libxml and
 * take what libxml reports about them for a fault of the library. */
int
wrappers_reach_libxml(void)
{
  void* block;
  int reached;

  reset_faults();
  remaining = 1;
  block = xmlMalloc(1);
  reached = injected;
  if(block)
    xmlFree(block);
  reset_faults();
  return reached;
}

void
reset_faults(void)
{
  remaining = injected = logs = located = 0;
  memset(&armed, 0, sizeof(armed));
  log_text[0] = '\0';
  late_logs = 0;
  writes_remaining = 0;
}
