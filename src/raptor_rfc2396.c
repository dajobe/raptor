/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * raptor_rfc2396.c - Raptor URI resolving from RFC2396 and RFC3986
 *
 * Copyright (C) 2004-2009, David Beckett http://www.dajobe.org/
 * Copyright (C) 2004-2004, University of Bristol, UK http://www.bristol.ac.uk/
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
#include <ctype.h>
#include <stdarg.h>
#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif
#ifdef HAVE_LIMITS_H
#include <limits.h>
#endif

/* Raptor includes */
#include "raptor2.h"
#include "raptor_internal.h"


#ifndef STANDALONE

static int
raptor_uri_ascii_scheme_start(unsigned char c)
{
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static int
raptor_uri_ascii_scheme_char(unsigned char c)
{
  return raptor_uri_ascii_scheme_start(c) || (c >= '0' && c <= '9') ||
         c == '+' || c == '-' || c == '.';
}

/**
 * raptor_new_uri_detail:
 * @uri_string: The URI string to split
 *
 * Create a URI detailed structure from a URI string.  URI schemes are
 * recognized using the ASCII URI scheme grammar.
 * 
 **/
raptor_uri_detail*
raptor_new_uri_detail(const unsigned char *uri_string)
{
  const unsigned char *s = NULL;
  unsigned char *b = NULL;
  raptor_uri_detail *ud;
  size_t uri_len;

  if(!uri_string)
    return NULL;

  uri_len = strlen((const char*)uri_string);

  /* The extra +5 is for the 5 \0s that may be added for each component 
   * even if the entire URI is empty 
   */
  if(1) {
    size_t alloc_size;
    size_t buf_extra = uri_len;

    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(buf_extra, 5))
      return NULL;
    buf_extra += 5;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(buf_extra, 1))
      return NULL;
    buf_extra++;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(sizeof(*ud), buf_extra))
      return NULL;
    alloc_size = sizeof(*ud) + buf_extra;

    ud = RAPTOR_CALLOC(raptor_uri_detail*, 1, alloc_size);
  }
  if(!ud)
    return NULL;
  ud->uri_len = uri_len;
  ud->buffer = (unsigned char*)((unsigned char*)ud + sizeof(raptor_uri_detail));
  
  s = uri_string;
  b = ud->buffer;


  /* Split the URI into it's syntactic components */

  /* 
   * scheme is checked in more detail since it is important
   * to recognise absolute URIs for resolving, and it is easy to do.
   *
   * scheme = alpha *( alpha | digit | "+" | "-" | "." )
   *    RFC 2396 section 3.1 Scheme Component
   */
  if(*s && raptor_uri_ascii_scheme_start(*s)) {
    s++;

    while(*s && raptor_uri_ascii_scheme_char(*s))
      s++;
  
    if(*s == ':') {
      /* it matches the URI scheme grammar, so store this as a scheme */
      ud->scheme = b;
      ud->scheme_len = s-uri_string;

      while(*uri_string != ':')
        *b++ = *uri_string++;
      
      *b++ = '\0';

      /* and move past the : */
      s++;
    } else
      s = uri_string;
  }


  /* authority */
  if(*s && s[1] && *s == '/' && s[1] == '/') {
    ud->authority = b;

    s += 2; /* skip "//" */
    
    while(*s && *s != '/' && *s != '?' && *s != '#')
      *b++ = *s++;
    
    ud->authority_len = b-ud->authority;
    
    *b++ = '\0';
  }


  /* path */
  if(*s && *s != '?' && *s != '#') {
    ud->path = b;
    
    while(*s && *s != '?' && *s != '#')
      *b++ = *s++;

    ud->path_len = b-ud->path;
    
    *b++ = '\0';
  }


  /* query */
  if(*s && *s == '?') {
    ud->query = b;
    
    s++;
    
    while(*s && *s != '#')
      *b++ = *s++;
    
    ud->query_len = b-ud->query;
    
    *b++ = '\0';
  }

  
  /* fragment identifier - RFC2396 Section 4.1 */
  if(*s && *s == '#') {
    ud->fragment = b;
    
    s++;
    
    while(*s)
      *b++ = *s++;
    
    ud->fragment_len = b-ud->fragment;
    
    *b='\0';
  }

  ud->is_hierarchical = (ud->path && *ud->path == '/');

  return ud;
}


void
raptor_free_uri_detail(raptor_uri_detail* uri_detail)
{
  /* Also frees the uri_detail->buffer allocated in raptor_uri_parse() */
  RAPTOR_FREE(raptor_uri_detail, uri_detail);
}


unsigned char*
raptor_uri_detail_to_string(raptor_uri_detail *ud, size_t* len_p)
{
  size_t len = 0;
  size_t add_len;
  unsigned char *buffer, *p;
  
  if(ud->scheme) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(ud->scheme_len, 1))
      return NULL;
    add_len = ud->scheme_len + 1; /* : */
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(len, add_len))
      return NULL;
    len += add_len;
  }
  if(ud->authority) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(ud->authority_len, 2))
      return NULL;
    add_len = ud->authority_len + 2; /* // */
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(len, add_len))
      return NULL;
    len += add_len;
  }
  if(ud->path) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(len, ud->path_len))
      return NULL;
    len += ud->path_len;
  }
  if(ud->query) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(ud->query_len, 1))
      return NULL;
    add_len = ud->query_len + 1; /* ? */
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(len, add_len))
      return NULL;
    len += add_len;
  }
  if(ud->fragment) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(ud->fragment_len, 1))
      return NULL;
    add_len = ud->fragment_len + 1; /* # */
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(len, add_len))
      return NULL;
    len += add_len;
  }

  if(RAPTOR_SIZE_T_ADD_OVERFLOWS(len, 1))
    return NULL;

  if(len_p)
    *len_p = len;

  buffer = RAPTOR_MALLOC(unsigned char*, len + 1);
  if(!buffer)
    return NULL;

  p = buffer;
  
  if(ud->scheme) {
    unsigned char *src = ud->scheme;
    while(*src)
      *p++ = *src++;
    *p++ = ':';
  }
  if(ud->authority) {
    unsigned char *src = ud->authority;
    *p++ = '/';
    *p++ = '/';
    while(*src)
      *p++ = *src++;
  }
  if(ud->path) {
    unsigned char *src = ud->path;
    while(*src)
      *p++ = *src++;
  }
  if(ud->query) {
    unsigned char *src = ud->query;
    *p++ = '?';
    while(*src)
      *p++ = *src++;
  }
  if(ud->fragment) {
    unsigned char *src = ud->fragment;
    *p++ = '#';
    while(*src)
      *p++ = *src++;
  }
  *p='\0';
  
  return buffer;
}


/*
 * raptor_uri_normalize_path_internal:
 * @path_buffer: URI/file path
 * @path_len: length of above
 * @is_uri: non-zero for RFC 3986 URI dot-segment semantics
 *
 * INTERNAL - normalize a URI or file path
 *
 * Return value: new path length or 0 on failure
 */
static size_t
raptor_uri_normalize_path_internal(unsigned char* path_buffer, size_t path_len,
                                   int is_uri)
{
  unsigned char *p, *cur, *prev, *s;
  unsigned char last_char;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  RAPTOR_DEBUG3("Input path \"%s\" (%zu)\n", (const char*)path_buffer, path_len);
#endif

  /* URI paths discard leading dot segments, unlike relative file paths. */
  if(is_uri) {
    p = path_buffer;
    while(!strncmp((const char*)p, "./", 2) ||
          !strncmp((const char*)p, "../", 3))
      p += (p[1] == '/') ? 2 : 3;
    if(!strcmp((const char*)p, ".."))
      p += 2;
    path_len -= (p - path_buffer);
    memmove(path_buffer, p, path_len + 1);
  }

  /* remove all "./" path components */
  for(p = (prev = path_buffer); *p; p++) {
    if(*p != '/')
      continue;

    if(p == (prev+1) && *prev == '.') {
      unsigned char *dest = prev;
      
      p++;
      while(*p)
        *dest++ = *p++;
      *dest= '\0';
      
      p = prev;
      path_len -= 2;
      if(!*p)
        break;
      /* The loop skips this character after removing ./; an empty URI
       * segment still advances the start of the following component. */
      if(is_uri && *p == '/')
        prev = p+1;
    } else {
      prev = p+1;
    }
  }
  
  if(p == (prev+1) && *prev == '.') {
    /* Remove "." at the end of a path */
    *prev = '\0';
    path_len--;
  }

  
#if defined(RAPTOR_DEBUG)
  if(path_len != strlen((const char*)path_buffer))
    RAPTOR_FATAL4("Path '%s' length %zu does not match calculated %zu.", (const char*)path_buffer, strlen((const char*)path_buffer), path_len);
#endif
    
  /* Remove all "<component>/../" path components */

  /*
   * The pointers:
   *            <component>/../<next>
   *       prev-^       cur-^
   * and p points to the previous prev (can be NULL)
   */
  prev = NULL;
  cur = NULL;
  p = NULL;
  last_char='\0';
  
  for(s = path_buffer; *s; last_char=*s++) {

    /* URI paths count empty components; file paths skip repeated slashes.
     * The first slash is the root, not an empty component. */
    if((*s != '/' || is_uri) &&
       ((!last_char && *s != '/') || last_char == '/')) {
      /* Store 2 path components */
      if(!prev)
        prev = s;
      else if(!cur)
        cur = s;
    }
    if(*s != '/')
      continue;


    /* Wait till there are two path components */
    if(!prev || !cur)
      continue;

#if defined(RAPTOR_DEBUG)
    if(path_len != strlen((const char*)path_buffer))
      RAPTOR_FATAL3("Path length %zu does not match calculated %zu.", strlen((const char*)path_buffer), path_len);
#endif
    
    /* If the current one is '..' */
    if(s == (cur+2) && cur[0] == '.' && cur[1] == '.') {
        
      /* and if the previous one isn't '..'
       * (which means it is beyond the root such as a path "/foo/../..")
       */
      if(cur != (prev+3) || prev[0] != '.' || prev[1] != '.') {
        unsigned char *dest = prev;
        
        /* remove the <component>/../<next>
         *       prev-^       cur-^ ^-s 
         */
        size_t len = s-prev+1; /* length of path component we are removing */

        /* Removing the first rootless URI component leaves its slash. */
        if(is_uri && prev == path_buffer)
          len--;
        else
          s++;
        while(*s)
          *dest++ = *s++;
        *dest = '\0';
        path_len -= len;
        if(path_len <= 0) {
          *path_buffer = '\0';
          return 0;
        }

        if(p && p < prev) {
          /* We know the previous prev path component and we didn't do
           * two adjustments in a row, so can adjust the
           * pointers to continue the newly shortened path:
           * s to the / before <next> (autoincremented by the loop)
           * prev to the previous prev path component
           * cur to NULL. Will be set by the next loop iteration since s
           *   points to a '/', last_char will be set to *s. */
          s = prev-1;
          prev = p;
          cur = NULL;
          p = NULL;
        } else {
          /* Otherwise must start from the beginning again.  The loop
           * increment skips the first character so record a leading
           * path component here. */
          prev = (*path_buffer != '/') ? path_buffer : NULL;
          cur = NULL;
          p = NULL;
          s = path_buffer;
        }
        
      } else {
        /* Both are '..' so neither can be removed, such as at the
         * start of a relative path "../../foo".  Shift the path
         * components stack so that cur is not left pointing at a
         * stale component. */
        p = prev;
        prev = cur;
        cur = NULL;
      }
      
    } else {
      /* otherwise this is not a special path component so 
       * shift the path components stack 
       */
      p = prev;
      prev = cur;
      cur = NULL;
    }

  } 

  
  if(prev && cur && s == (cur+2) && cur[0] == '.' && cur[1] == '.' &&
     (cur != (prev+3) || prev[0] != '.' || prev[1] != '.')) {
    /* Remove <component>/.. at the end of the path unless the
     * component is also '..' */
    *prev = '\0';
    path_len -= (s-prev);
    if(!path_len && is_uri) {
      path_buffer[0] = '/';
      path_buffer[1] = '\0';
      path_len = 1;
    }
  }


#if defined(RAPTOR_DEBUG)
  if(path_len != strlen((const char*)path_buffer))
    RAPTOR_FATAL3("Path length %zu does not match calculated %zu.", strlen((const char*)path_buffer), path_len);
#endif

  /* RFC3986 Appendix C.2 / 5.4.2 Abnormal Examples
   * Remove leading /../ and /./ and a remaining /.. path
   */
  for(p = path_buffer; p; ) {
    if(!strncmp((const char *)p, "/../", 4)) {
      path_len -= 3;
      memmove(p, p+3, path_len+1);
    } else if(!strncmp((const char *)p, "/./", 3)) {
      path_len -= 2;
      memmove(p, p+2, path_len+1);
    } else if(!strcmp((const char *)p, "/..")) {
      p[1] = '\0';
      path_len = 1;
      break;
    } else
      break;
  }

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  fprintf(stderr, "  Normalized path \"%s\" (%zu)\n", path_buffer, path_len);
#endif

  return path_len;
}


/* File paths retain their filesystem semantics for repeated slashes. */
size_t
raptor_uri_normalize_path(unsigned char* path_buffer, size_t path_len)
{
  return raptor_uri_normalize_path_internal(path_buffer, path_len, 0);
}


/*
 * raptor_uri_remove_dot_segments:
 * @path_buffer: URI path, updated in place
 * @path_len: length of above
 *
 * INTERNAL - RFC 3986 section 5.2.4 remove_dot_segments for a URI path
 *
 * Return value: new path length or 0 on failure
 */
size_t
raptor_uri_remove_dot_segments(unsigned char* path_buffer, size_t path_len)
{
  return raptor_uri_normalize_path_internal(path_buffer, path_len, 1);
}


/**
 * raptor_uri_resolve_uri_reference:
 * @base_uri: Base URI string, required for non-absolute references
 * @reference_uri: Reference URI string
 * @buffer: Destination URI output buffer
 * @length: Capacity of destination output buffer, including NUL terminator
 *
 * Resolve a URI against a base URI to create a new absolute URI.
 * 
 * Return value: length of resolved string or 0 on failure (such as @buffer too small,
 * NULL, zero-length, or missing base URI for a non-absolute reference)
 **/
size_t
raptor_uri_resolve_uri_reference(const unsigned char *base_uri,
                                 const unsigned char *reference_uri,
                                 unsigned char *buffer, size_t length)
{
  raptor_uri_detail *ref = NULL;
  raptor_uri_detail *base = NULL;
  raptor_uri_detail result; /* static - pointers go to inside ref or base */
  unsigned char *path_buffer = NULL;
  unsigned char *p;
  size_t result_len = 0;
  size_t l;
  size_t add_len;
  
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  RAPTOR_DEBUG4("base uri='%s', reference_uri='%s, buffer size %d\n",
                (base_uri ? (const char*)base_uri : "NULL"),
                (reference_uri ? (const char*)reference_uri : "NULL"),
                (int)length);
#endif

  if(!buffer || !length)
    return 0;

  *buffer = '\0';
  memset(&result, 0, sizeof(result));

  ref = raptor_new_uri_detail(reference_uri);
  if(!ref)
    goto resolve_tidy;
  

  /* is reference URI "" or "#frag"? */
  if(!ref->scheme && !ref->authority && !ref->path && !ref->query) {
    unsigned char c;

    if(!base_uri) {
      result_len = 0;
      goto resolve_tidy;
    }

    /* Copy base URI to result up to '\0' or '#' */
    for(p = buffer, l = length;
        (c = *base_uri) && c != '#' && l;
        p++, base_uri++, l--)
      *p = c;

    if(!l) {
      result_len = 0;
      goto resolve_tidy;
    }
    *p = '\0';
    
    if(ref->fragment) {
      /* Append any fragment */
      if(l < 2 || ref->fragment_len > (l - 2)) {
        result_len = 0;
        goto resolve_tidy;
      }

      *p++ = '#';
      l--;
      if(ref->fragment_len) {
        memcpy(p, ref->fragment, ref->fragment_len);
        p += ref->fragment_len;
        l -= ref->fragment_len;
      }
      *p = '\0';
    }

    result_len = p - buffer;
    goto resolve_tidy;
  }
  
  /* reference has a scheme - is an absolute URI */
  if(ref->scheme) {
    /* Copy over schema and authority */
    result.scheme = ref->scheme;
    result.scheme_len = ref->scheme_len;
    result.authority = ref->authority;
    result.authority_len = ref->authority_len;
    
    /* Allocate path so it can be normalized below */
    result.path_len = ref->path_len;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.path_len, 1)) {
      result_len = 0;
      goto resolve_tidy;
    }
    path_buffer = RAPTOR_MALLOC(unsigned char*, result.path_len + 1);
    if(!path_buffer) {
      result_len = 0;
      goto resolve_tidy;
    }
    if(ref->path_len)
      memcpy(path_buffer, ref->path, ref->path_len);
    path_buffer[result.path_len] = '\0';
    result.path = path_buffer;

    goto normalize;
  }
  

  /* now the reference URI must be schemeless, i.e. relative */
  base = raptor_new_uri_detail(base_uri);
  if(!base)
    goto resolve_tidy;

  /* result URI must be of the base URI scheme */
  result.scheme = base->scheme;
  result.scheme_len = base->scheme_len;
  
  /* an authority is given ( [user:pass@]hostname[:port] for http)
   * so the reference URI is like //authority
   */
  if(ref->authority) {
    result.authority = ref->authority;
    result.authority_len = ref->authority_len;

    if(!ref->path)
      goto resolve_end;

    /* RFC 3986 5.2.2: the reference path has dot segments removed
     * (issue #103) */
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(ref->path_len, 1)) {
      result_len = 0;
      goto resolve_tidy;
    }
    path_buffer = RAPTOR_MALLOC(unsigned char*, ref->path_len + 1);
    if(!path_buffer) {
      result_len = 0;
      goto resolve_tidy;
    }
    memcpy(path_buffer, ref->path, ref->path_len);
    path_buffer[ref->path_len] = '\0';
    result.path = path_buffer;
    result.path_len = ref->path_len;
    goto normalize;
  }

  /* no - so now we have path (maybe with query, fragment) relative to base */
  result.authority = base->authority;
  result.authority_len = base->authority_len;
    

  if(ref->is_hierarchical) {
    /* if the reference path is absolute then just copy the reference
     * path to the result and normalize.  Every other reference is
     * merged with the base path below, including references against
     * a base with a rootless path such as urn:a/b (issue #101).
     */
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(ref->path_len, 1)) {
      result_len = 0;
      goto resolve_tidy;
    }
    path_buffer = RAPTOR_MALLOC(unsigned char*, ref->path_len + 1);
    if(!path_buffer) {
      result_len = 0;
      goto resolve_tidy;
    }
    result.path = path_buffer;
    result.path_len = ref->path_len;
    if(ref->path)
      memcpy(path_buffer, ref->path, result.path_len);
    path_buffer[result.path_len] = '\0';
    goto normalize;
  }


  /* need to resolve relative path */

  /* Build the result path in path_buffer */
  result.path_len = 0;

  if(base->path) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.path_len, base->path_len)) {
      result_len = 0;
      goto resolve_tidy;
    }
    result.path_len += base->path_len;
  } else if(ref->path && base->authority) {
    /* RFC 3986 5.2.3: a base with an authority and an empty path
     * merges as "/" followed by the reference path, so add a missing
     * "/" base path - makes the base URI 1 character longer.  A
     * reference with no path keeps the empty base path, and a base
     * without an authority merges as the reference path alone. */
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(base->uri_len, 1)) {
      result_len = 0;
      goto resolve_tidy;
    }
    base->path = (unsigned char*)"/"; /* static, but copied and not free()d  */
    base->path_len = 1;
    base->uri_len++;
    result.path_len++;
  }

  if(ref->path) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.path_len, ref->path_len)) {
      result_len = 0;
      goto resolve_tidy;
    }
    result.path_len += ref->path_len;
  }

  /* the resulting path can be no longer than result.path_len */
  if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.path_len, 1)) {
    result_len = 0;
    goto resolve_tidy;
  }
  path_buffer = RAPTOR_MALLOC(unsigned char*, result.path_len + 1);
  if(!path_buffer) {
    result_len = 0;
    goto resolve_tidy;
  }
  result.path = path_buffer;
  *path_buffer = '\0';

  if(!ref->path) {
    /* If there is no reference path, copy the full base over.
     * RFC 3986 5.2.2 uses the base path as it is, without removing
     * dot segments (issue #105). */
    result.path_len = base->path_len;
    if(base->path)
      memcpy(path_buffer, base->path, result.path_len);
    path_buffer[result.path_len] = '\0';
    goto resolve_end;
  } else {
    /* Otherwise copy the base path up to and including its last "/",
     * or none of it when it has no "/", then append the ref path
     * (RFC 3986 5.2.3) */
    result.path_len = 0;
    if(base->path) {
      for(p = base->path + base->path_len; p > base->path && p[-1] != '/'; p--)
        ;
      result.path_len = p - base->path;
      if(result.path_len)
        memcpy(path_buffer, base->path, result.path_len);
    }

    memcpy(path_buffer + result.path_len, ref->path, ref->path_len + 1);
    result.path_len += ref->path_len;
  }
  path_buffer[result.path_len] = '\0';

  normalize:

  result.path_len = raptor_uri_normalize_path_internal(path_buffer,
                                                       result.path_len, 1);
  
  resolve_end:
  
  if(ref->query) {
    result.query = ref->query;
    result.query_len = ref->query_len;
  }
  
  if(ref->fragment) {
    result.fragment = ref->fragment;
    result.fragment_len = ref->fragment_len;
  }
  
  l = 0;
  if(result.scheme) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.scheme_len, 1)) {
      result_len = 0;
      goto resolve_tidy;
    }
    add_len = result.scheme_len + 1;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(l, add_len)) {
      result_len = 0;
      goto resolve_tidy;
    }
    l += add_len;
  }
  if(result.authority) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.authority_len, 2)) {
      result_len = 0;
      goto resolve_tidy;
    }
    add_len = result.authority_len + 2;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(l, add_len)) {
      result_len = 0;
      goto resolve_tidy;
    }
    l += add_len;
  }
  if(result.path) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(l, result.path_len)) {
      result_len = 0;
      goto resolve_tidy;
    }
    l += result.path_len;
  }
  if(result.query) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.query_len, 1)) {
      result_len = 0;
      goto resolve_tidy;
    }
    add_len = result.query_len + 1;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(l, add_len)) {
      result_len = 0;
      goto resolve_tidy;
    }
    l += add_len;
  }
  if(result.fragment) {
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(result.fragment_len, 1)) {
      result_len = 0;
      goto resolve_tidy;
    }
    add_len = result.fragment_len + 1;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(l, add_len)) {
      result_len = 0;
      goto resolve_tidy;
    }
    l += add_len;
  }

  if(l >= length) {
    /* Output buffer is too small (need one byte for NUL terminator) */
    result_len = 0;
    goto resolve_tidy;
  }

  p = buffer;
  if(result.scheme) {
    memcpy(p, result.scheme, result.scheme_len);
    p += result.scheme_len;
    *p++ = ':';
  }
  
  if(result.authority) {
    *p++ = '/';
    *p++ = '/';
    memcpy(p, result.authority, result.authority_len);
    p+= result.authority_len;
  }
  
  if(result.path) {
    memcpy(p, result.path, result.path_len);
    p+= result.path_len;
  }
  
  if(result.query) {
    *p++ = '?';
    memcpy(p, result.query, result.query_len);
    p+= result.query_len;
  }
  
  if(result.fragment) {
    *p++ = '#';
    memcpy(p, result.fragment, result.fragment_len);
    p+= result.fragment_len;
  }
  *p = '\0';
  
  result_len = p - buffer;

  resolve_tidy:
  if(path_buffer)
    RAPTOR_FREE(char*, path_buffer);
  if(base)
    raptor_free_uri_detail(base);
  if(ref)
    raptor_free_uri_detail(ref);

#ifdef RAPTOR_DEBUG
  RAPTOR_ASSERT(result_len && strlen((const char*)buffer) != result_len,
                "URI string is not declared length");
#endif

  return result_len;
}

#endif



#ifdef STANDALONE

#include <stdio.h>

/* one more prototype */
int main(int argc, char *argv[]);

static const char *program;

#define N_CASES(array) (sizeof(array) / sizeof(array[0]))

/* The base URI of the RFC 3986 section 5.4 examples */
#define RFC3986_BASE "http://a/b/c/d;p?q"


/*
 * Tests are grouped by the RFC 3986 section they exercise and each case
 * carries a label naming that section, so a failure names the part of
 * the specification that broke.  Regression tests for earlier bugs sit
 * under the section they exercise, tagged with their issue number.
 */

/*
 * A resolution case: resolving reference against base must give the
 * RFC 3986 result in expected.
 *
 * Known bugs: when issue is non-zero, raptor currently gives
 * raptor_result instead of expected.  The case passes while that stays
 * true and fails once the bug is fixed, so that the row is changed to a
 * normal one (issue 0) in the same change as the fix.
 */
struct resolve_case {
  const char *label;
  const char *base;
  const char *reference;
  const char *expected;
  int issue;
  const char *raptor_result;
};

/* A parse case: the five components of uri, NULL when undefined */
struct parse_case {
  const char *label;
  const char *uri;
  const char *scheme;
  const char *authority;
  const char *path;
  const char *query;
  const char *fragment;
};

/* A remove_dot_segments case; rule is the step of the algorithm used */
struct dot_segment_case {
  const char *rule;
  const char *input;
  const char *output;
};

/* A file path normalization case (raptor-specific, not RFC 3986) */
struct file_path_case {
  const char *input;
  const char *output;
};


static int
check_resolve_case(const struct resolve_case *c)
{
  unsigned char buffer[1024];
  const char *got = (const char*)buffer;
  size_t len;

  len = raptor_uri_resolve_uri_reference((const unsigned char*)c->base,
                                         (const unsigned char*)c->reference,
                                         buffer, sizeof(buffer));

  /* The returned length must end at the NUL terminator */
  if(len >= sizeof(buffer) || buffer[len] != '\0' ||
     strlen(got) != len) {
    fprintf(stderr,
            "%s: %s: resolving <%s> against <%s> returned length %lu "
            "that does not match the result\n",
            program, c->label, c->reference, c->base, (unsigned long)len);
    return 1;
  }

  if(!c->issue) {
    if(strcmp(got, c->expected)) {
      fprintf(stderr,
              "%s: %s: resolving <%s> against <%s> gave <%s>, "
              "expected <%s>\n",
              program, c->label, c->reference, c->base, got, c->expected);
      return 1;
    }
    return 0;
  }

  if(!strcmp(got, c->expected)) {
    fprintf(stderr,
            "%s: %s: resolving <%s> against <%s> now gives the RFC result "
            "<%s>; issue #%d looks fixed, so make this a normal row\n",
            program, c->label, c->reference, c->base, got, c->issue);
    return 1;
  }
  if(strcmp(got, c->raptor_result)) {
    fprintf(stderr,
            "%s: %s: resolving <%s> against <%s> gave <%s>; known bug #%d "
            "was recorded as giving <%s> (RFC result <%s>)\n",
            program, c->label, c->reference, c->base, got, c->issue,
            c->raptor_result, c->expected);
    return 1;
  }
  return 0;
}


static int
check_resolve_cases(const struct resolve_case *cases, size_t count)
{
  int failures = 0;
  size_t i;

  for(i = 0; i < count; i++)
    failures += check_resolve_case(&cases[i]);
  return failures;
}


static int
check_component(const struct parse_case *c, const char *name,
                const unsigned char *got, size_t got_len,
                const char *expected)
{
  if(!got) {
    if(got_len) {
      fprintf(stderr,
              "%s: %s: <%s> %s is undefined but has length %lu\n",
              program, c->label, c->uri, name, (unsigned long)got_len);
      return 1;
    }
    /* raptor leaves an empty path NULL; RFC 3986 section 3.3 says the
     * path is always defined, though it may be empty */
    if(!expected || (!strcmp(name, "path") && !*expected))
      return 0;
    fprintf(stderr,
            "%s: %s: <%s> %s is undefined, expected '%s'\n",
            program, c->label, c->uri, name, expected);
    return 1;
  }

  if(!expected) {
    fprintf(stderr,
            "%s: %s: <%s> %s is '%s', expected undefined\n",
            program, c->label, c->uri, name, (const char*)got);
    return 1;
  }

  if(got_len != strlen(expected) || memcmp(got, expected, got_len) ||
     got[got_len] != '\0') {
    fprintf(stderr,
            "%s: %s: <%s> %s is '%s' (length %lu), expected '%s'\n",
            program, c->label, c->uri, name, (const char*)got,
            (unsigned long)got_len, expected);
    return 1;
  }
  return 0;
}


static int
check_parse_case(const struct parse_case *c)
{
  raptor_uri_detail *ud;
  unsigned char *rebuilt;
  size_t rebuilt_len = 0;
  int failures = 0;

  ud = raptor_new_uri_detail((const unsigned char*)c->uri);
  if(!ud) {
    fprintf(stderr, "%s: %s: <%s> FAILED to parse\n",
            program, c->label, c->uri);
    return 1;
  }

  failures += check_component(c, "scheme", ud->scheme, ud->scheme_len,
                              c->scheme);
  failures += check_component(c, "authority", ud->authority,
                              ud->authority_len, c->authority);
  failures += check_component(c, "path", ud->path, ud->path_len, c->path);
  failures += check_component(c, "query", ud->query, ud->query_len,
                              c->query);
  failures += check_component(c, "fragment", ud->fragment, ud->fragment_len,
                              c->fragment);

  /* RFC 3986 5.3 Component Recomposition gives back the parsed URI */
  rebuilt = raptor_uri_detail_to_string(ud, &rebuilt_len);
  if(!rebuilt || rebuilt_len != strlen(c->uri) ||
     strcmp((const char*)rebuilt, c->uri)) {
    fprintf(stderr, "%s: RFC 3986 5.3: recomposing <%s> gave <%s>\n",
            program, c->uri, rebuilt ? (const char*)rebuilt : "(NULL)");
    failures++;
  }

  if(rebuilt)
    RAPTOR_FREE(char*, rebuilt);
  raptor_free_uri_detail(ud);
  return failures;
}


static int
check_dot_segment_case(const struct dot_segment_case *c)
{
  unsigned char buffer[1024];
  size_t len;

  strcpy((char*)buffer, c->input);
  len = raptor_uri_remove_dot_segments(buffer, strlen(c->input));

  if(strcmp((const char*)buffer, c->output) || len != strlen(c->output)) {
    fprintf(stderr,
            "%s: RFC 3986 5.2.4 rule %s: remove_dot_segments(%s) gave "
            "'%s' (%lu), expected '%s'\n",
            program, c->rule, c->input, (const char*)buffer,
            (unsigned long)len, c->output);
    return 1;
  }
  return 0;
}


static int
check_file_path_case(const struct file_path_case *c)
{
  unsigned char buffer[1024];
  size_t len;

  strcpy((char*)buffer, c->input);
  len = raptor_uri_normalize_path(buffer, strlen(c->input));

  if(strcmp((const char*)buffer, c->output) || len != strlen(c->output)) {
    fprintf(stderr,
            "%s: file path: raptor_uri_normalize_path(%s) gave '%s' (%lu), "
            "expected '%s'\n",
            program, c->input, (const char*)buffer, (unsigned long)len,
            c->output);
    return 1;
  }
  return 0;
}


/* RFC 3986 1.1.2, 3, 4.1 and Appendix B: parsed components.
 * NULL is an undefined component; the path is always defined. */
static const struct parse_case rfc3986_parse[] = {
  { "RFC 3986 1.1.2", "ftp://ftp.is.co.za/rfc/rfc1808.txt", "ftp",
    "ftp.is.co.za", "/rfc/rfc1808.txt", NULL, NULL },
  { "RFC 3986 1.1.2", "http://www.ietf.org/rfc/rfc2396.txt", "http",
    "www.ietf.org", "/rfc/rfc2396.txt", NULL, NULL },
  { "RFC 3986 1.1.2", "ldap://[2001:db8::7]/c=GB?objectClass?one", "ldap",
    "[2001:db8::7]", "/c=GB", "objectClass?one", NULL },
  { "RFC 3986 1.1.2", "mailto:John.Doe@example.com", "mailto", NULL,
    "John.Doe@example.com", NULL, NULL },
  { "RFC 3986 1.1.2", "news:comp.infosystems.www.servers.unix", "news", NULL,
    "comp.infosystems.www.servers.unix", NULL, NULL },
  { "RFC 3986 1.1.2", "tel:+1-816-555-1212", "tel", NULL, "+1-816-555-1212",
    NULL, NULL },
  { "RFC 3986 1.1.2", "telnet://192.0.2.16:80/", "telnet", "192.0.2.16:80",
    "/", NULL, NULL },
  { "RFC 3986 1.1.2", "urn:oasis:names:specification:docbook:dtd:xml:4.1.2",
    "urn", NULL, "oasis:names:specification:docbook:dtd:xml:4.1.2", NULL,
    NULL },
  { "RFC 3986 3", "foo://example.com:8042/over/there?name=ferret#nose", "foo",
    "example.com:8042", "/over/there", "name=ferret", "nose" },
  { "RFC 3986 3", "urn:example:animal:ferret:nose", "urn", NULL,
    "example:animal:ferret:nose", NULL, NULL },
  { "RFC 3986 3.1", "HTTP://A/", "HTTP", "A", "/", NULL, NULL },
  { "RFC 3986 3.1", "a+b-c.9:x", "a+b-c.9", NULL, "x", NULL, NULL },
  { "raptor extension, RFC 3986 3.1", "1a:x", NULL, NULL, "1a:x", NULL, NULL },
  { "raptor extension, RFC 3986 3.1", "not_scheme:blah", NULL, NULL,
    "not_scheme:blah", NULL, NULL },
  { "RFC 3986 3.2", "//", NULL, "", "", NULL, NULL },
  { "RFC 3986 3.2", "http://u:p@h:80/x", "http", "u:p@h:80", "/x", NULL,
    NULL },
  { "RFC 3986 3.2", "file:///x", "file", "", "/x", NULL, NULL },
  { "RFC 3986 3.3", "mailto:fred@example.com", "mailto", NULL,
    "fred@example.com", NULL, NULL },
  { "RFC 3986 3.3", "foo://info.example.com?fred", "foo", "info.example.com",
    "", "fred", NULL },
  { "RFC 3986 3.3", "http:", "http", NULL, "", NULL, NULL },
  { "RFC 3986 3.4", "http://a/b?", "http", "a", "/b", "", NULL },
  { "RFC 3986 3.4", "http://a/b?x/?y#z/?w", "http", "a", "/b", "x/?y",
    "z/?w" },
  { "RFC 3986 3.5", "http://a/b#", "http", "a", "/b", NULL, "" },
  { "RFC 3986 3.5", "?#", NULL, NULL, "", "", "" },
  { "RFC 3986 B", "http://www.ics.uci.edu/pub/ietf/uri/#Related", "http",
    "www.ics.uci.edu", "/pub/ietf/uri/", NULL, "Related" },
  { "RFC 2396 1.3",
    "gopher://spinaltap.micro.umn.edu/00/Weather/California/Los%20Angeles",
    "gopher", "spinaltap.micro.umn.edu",
    "/00/Weather/California/Los%20Angeles", NULL, NULL },
  { "RFC 2396 1.3", "http://www.math.uio.no/faq/compression-faq/part1.html",
    "http", "www.math.uio.no", "/faq/compression-faq/part1.html", NULL, NULL },
  { "RFC 2396 1.3", "mailto:mduerst@ifi.unizh.ch", "mailto", NULL,
    "mduerst@ifi.unizh.ch", NULL, NULL },
  { "RFC 2396 1.3", "telnet://melvyl.ucop.edu/", "telnet", "melvyl.ucop.edu",
    "/", NULL, NULL },
  { "RFC 3986 4.1", "", NULL, NULL, "", NULL, NULL },
  { "RFC 3986 5.3", "http://example.org/path?foo=1#bar", "http", "example.org",
    "/path", "foo=1", "bar" },
};

/* RFC 3986 5.2.4 Remove Dot Segments, called directly with URI
 * semantics.  The rule column names the step of the algorithm
 * exercised; "example" rows are the section's worked examples. */
static const struct dot_segment_case rfc3986_5_2_4_dots[] = {
  { "example", "/a/b/c/./../../g", "/a/g" },
  { "example", "mid/content=5/../6", "mid/6" },
  { "A", "../a", "a" },
  { "A", "./a", "a" },
  { "A", "../../a/b", "a/b" },
  { "B", "/./a", "/a" },
  { "B", "/.", "/" },
  { "B", "/a/./b", "/a/b" },
  { "C", "/a/../b", "/b" },
  { "C", "/a/..", "/" },
  { "C", "/..", "/" },
  { "C", "/a/b/../../..", "/" },
  { "C", "a/..", "/" },
  { "C", "a/../b", "/b" },
  /* Used to underflow (GitHub issue 70) */
  { "C", ".&/../", "/" },
  { "D", ".", "" },
  { "D", "..", "" },
  { "E", "/a/b", "/a/b" },
  { "E", "a", "a" },
  { "E", "/a/.b/c./..d/d../", "/a/.b/c./..d/d../" },
  { "E", "/a/%2E%2E/b", "/a/%2E%2E/b" },
  { "empty", "/a//../b", "/a/b" },
  { "empty", "//..", "/" },
  { "empty", "/a//b/../..", "/a/" },
};

/* RFC 3986 4.2 Relative Reference */
static const struct resolve_case rfc3986_4_2[] = {
  { "RFC 3986 4.2", RFC3986_BASE, "./this:that", "http://a/b/c/this:that", 0,
    NULL },
  { "RFC 3986 4.2", RFC3986_BASE, "this:that", "this:that", 0, NULL },
  /* raptor-specific: "_" is not a scheme character (3.1), so this is a
   * relative path; the Appendix B regex would read a scheme */
  { "raptor extension, RFC 3986 4.2", "foo:", "not_scheme:blah",
    "foo:not_scheme:blah", 0, NULL },
};

/* RFC 3986 5.2.1 Pre-parse the Base URI: a base fragment is not part of the
 * base */
static const struct resolve_case rfc3986_5_2_1[] = {
  { "RFC 3986 5.2.1", "http://a/b/c/d;p?q#f", "g", "http://a/b/c/g", 0, NULL },
  { "RFC 3986 5.2.1", "http://a/b/c/d;p?q#f", "", RFC3986_BASE, 0, NULL },
  { "RFC 3986 5.2.1", "http://a/b/c/d;p?q#f", "#s", "http://a/b/c/d;p?q#s", 0,
    NULL },
  { "RFC 3986 5.2.1", "http://a/b/c/d;p?q#f", "?y", "http://a/b/c/d;p?y", 0,
    NULL },
};

/* RFC 3986 5.2.2 Transform References */
static const struct resolve_case rfc3986_5_2_2[] = {
  /* An absolute reference replaces the base and is normalized */
  { "RFC 3986 5.2.2", "http://example.org/dir/file",
    "http://another.example.org/dir2/file2",
    "http://another.example.org/dir2/file2", 0, NULL },
  { "RFC 3986 5.2.2", RFC3986_BASE, "http://x/a/../b", "http://x/b", 0, NULL },
  /* Mantis 556 */
  { "RFC 3986 5.2.2", "http://example.com/folder1/folder2/",
    "http://example.com/folder1/folder2/../folder1/../entity1",
    "http://example.com/folder1/entity1", 0, NULL },
  /* Query and fragment are not dot-segment processed (RDFa 1.1 test 0114) */
  { "RFC 3986 5.2.2", "http://example.org/file", "?foo=bar../baz",
    "http://example.org/file?foo=bar../baz", 0, NULL },
  /* Defined but empty query and fragment are kept (5.3) */
  { "RFC 3986 5.2.2", RFC3986_BASE, "?", "http://a/b/c/d;p?", 0, NULL },
  { "RFC 3986 5.2.2", RFC3986_BASE, "#", "http://a/b/c/d;p?q#", 0, NULL },
  { "RFC 3986 5.2.2", RFC3986_BASE, "g?", "http://a/b/c/g?", 0, NULL },
  { "RFC 3986 5.2.2", RFC3986_BASE, "g#", "http://a/b/c/g#", 0, NULL },
  { "RFC 3986 5.2.2", "http://a/b?", "g", "http://a/g", 0, NULL },
  { "RFC 3986 5.2.2", "http://a/b?", "#s", "http://a/b?#s", 0, NULL },
  /* Query, fragment and absolute-path references need no merge */
  { "RFC 3986 5.2.2", "http://a", "?y", "http://a?y", 0, NULL },
  { "RFC 3986 5.2.2", "http://a?q", "#s", "http://a?q#s", 0, NULL },
  { "RFC 3986 5.2.2", "http://a", "/g", "http://a/g", 0, NULL },
  { "RFC 3986 5.2.2", "urn:x", "#s", "urn:x#s", 0, NULL },
  /* A reference without a path copies the base path unchanged */
  { "RFC 3986 5.2.2", "http://a/x/../b", "#s", "http://a/x/../b#s", 0, NULL },
  { "RFC 3986 5.2.2", "http://a/x/../b", "", "http://a/x/../b", 0, NULL },
  { "RFC 3986 5.2.2", "http://a/x/../b", "?y", "http://a/x/../b?y", 0, NULL },
  /* Network-path references */
  { "RFC 3986 5.2.2", RFC3986_BASE, "//g/x", "http://g/x", 0, NULL },
  { "RFC 3986 5.2.2", "http://a", "//b/g", "http://b/g", 0, NULL },
  { "RFC 3986 5.2.2", RFC3986_BASE, "//g/x/../y", "http://g/y", 0, NULL },
  { "RFC 3986 5.2.2", RFC3986_BASE, "//g/.", "http://g/", 0, NULL },
  /* A path-less reference keeps a non-hierarchical base path */
  { "RFC 3986 5.2.2", "urn:example:x", "?y", "urn:example:x?y", 0, NULL },
  { "RFC 3986 5.2.2", "mailto:a@b", "?y#s", "mailto:a@b?y#s", 0, NULL },
};

/* RFC 3986 5.2.3 Merge Paths */
static const struct resolve_case rfc3986_5_2_3[] = {
  /* A base with an authority and an empty path merges as "/" + path (issue
   * #100) */
  { "RFC 3986 5.2.3", "http://a", "g", "http://a/g", 0, NULL },
  { "RFC 3986 5.2.3", "http://a", "./g/x", "http://a/g/x", 0, NULL },
  { "RFC 3986 5.2.3", "http://a", "x/y", "http://a/x/y", 0, NULL },
  { "RFC 3986 5.2.3", "http://a", "../g", "http://a/g", 0, NULL },
  { "RFC 3986 5.2.3", "http://a", "..", "http://a/", 0, NULL },
  { "RFC 3986 5.2.3", "http://a", ".", "http://a/", 0, NULL },
  { "RFC 3986 5.2.3", "http://a", "g?y#s", "http://a/g?y#s", 0, NULL },
  { "RFC 3986 5.2.3", "http://a?q", "g", "http://a/g", 0, NULL },
  { "RFC 3986 5.2.3", "file://", "g", "file:///g", 0, NULL },
  { "RFC 3986 5.2.3", "http://a/", "g", "http://a/g", 0, NULL },
  /* A base path without "/" is replaced entirely (Mantis 177) */
  { "RFC 3986 5.2.3", "foo:1234", "9999", "foo:9999", 0, NULL },
  { "RFC 3986 5.2.3", "urn:x", "g", "urn:g", 0, NULL },
  /* A rootless base path keeps all but its last segment */
  { "RFC 3986 5.2.3", "foo:a/b", "g", "foo:a/g", 0, NULL },
  { "RFC 3986 5.2.3", "urn:example:a/b", "c", "urn:example:a/c", 0, NULL },
  /* Authority subcomponents are kept */
  { "RFC 3986 5.2.3", "http://a:8042/b/c", "../g", "http://a:8042/g", 0,
    NULL },
  { "RFC 3986 5.2.3", "http://u:p@a/b/c", "g", "http://u:p@a/b/g", 0, NULL },
  { "RFC 3986 5.2.3", "ldap://[2001:db8::7]/c=GB?objectClass?one", "x",
    "ldap://[2001:db8::7]/x", 0, NULL },
};

/* RFC 3986 5.2.4 Remove Dot Segments, through resolution */
static const struct resolve_case rfc3986_5_2_4[] = {
  /* Extra .. segments above the root are removed (RDF xml:base) */
  { "RFC 3986 5.2.4", "http://example.org/bpath/cpath/d;p?querystr#frag",
    "gpath/../../../hpath", "http://example.org/hpath", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/dir/file", "../../../absfile",
    "http://example.org/absfile", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/dir/file", "../..",
    "http://example.org/", 0, NULL },
  { "RFC 3986 5.2.4", RFC3986_BASE,
    "../../../../../../../../../../../../../../../../../../../../g",
    "http://a/g", 0, NULL },
  /* Percent-encoded dots are not dot-segments (2.3) */
  { "RFC 3986 5.2.4", RFC3986_BASE, "%2E%2E/g", "http://a/b/c/%2E%2E/g", 0,
    NULL },
  { "RFC 3986 5.2.4", RFC3986_BASE, "g/%2e/h", "http://a/b/c/g/%2e/h", 0,
    NULL },
  /* Empty segments count when removing .. (issue #95) */
  { "RFC 3986 5.2.4", "http://example.org//de//ghi", "../xyz",
    "http://example.org//de/xyz", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org//de//ghi", "..",
    "http://example.org//de/", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org//de//ghi", "../../xyz",
    "http://example.org//xyz", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org//de//ghi", "../../../xyz",
    "http://example.org/xyz", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org//de///ghi", "../../xyz",
    "http://example.org//de/xyz", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org//de//ghi", "../xyz?q#f",
    "http://example.org//de/xyz?q#f", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "/de//../xyz",
    "http://example.org/de/xyz", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "/.//.//..",
    "http://example.org//", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "/a/.//./../..",
    "http://example.org/", 0, NULL },
  /* Rootless paths keep the "/" left by removing "/.." */
  { "RFC 3986 5.2.4", "http://example.org/", "example:x//..//../..",
    "example:/", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "example:x//..//../../y",
    "example:/y", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "example:..//..//../x",
    "example:/x", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "example:./..//..//..",
    "example:/", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "example:x/..", "example:/", 0,
    NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "example:x/../y?q#f",
    "example:/y?q#f", 0, NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "example:..", "example:", 0,
    NULL },
  { "RFC 3986 5.2.4", "http://example.org/", "example:x//y", "example:x//y", 0,
    NULL },
  /* The RFC result here starts "//" with no authority, so it reads back
   * with authority "g" */
  { "RFC 3986 5.2.4", "foo:/a/b", "..//g", "foo://g", 0, NULL },
};

/* RFC 3986 5.4.1 Normal Examples (verbatim) */
static const struct resolve_case rfc3986_5_4_1[] = {
  { "RFC 3986 5.4.1", RFC3986_BASE, "g:h", "g:h", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "g", "http://a/b/c/g", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "./g", "http://a/b/c/g", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "g/", "http://a/b/c/g/", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "/g", "http://a/g", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "//g", "http://g", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "?y", "http://a/b/c/d;p?y", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "g?y", "http://a/b/c/g?y", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "#s", "http://a/b/c/d;p?q#s", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "g#s", "http://a/b/c/g#s", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "g?y#s", "http://a/b/c/g?y#s", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, ";x", "http://a/b/c/;x", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "g;x", "http://a/b/c/g;x", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "g;x?y#s", "http://a/b/c/g;x?y#s", 0,
    NULL },
  /* In RFC 2396 Appendix C this was an abnormal example */
  { "RFC 3986 5.4.1", RFC3986_BASE, "", RFC3986_BASE, 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, ".", "http://a/b/c/", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "./", "http://a/b/c/", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "..", "http://a/b/", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "../", "http://a/b/", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "../g", "http://a/b/g", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "../..", "http://a/", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "../../", "http://a/", 0, NULL },
  { "RFC 3986 5.4.1", RFC3986_BASE, "../../g", "http://a/g", 0, NULL },
};

/* RFC 3986 5.4.2 Abnormal Examples (verbatim) */
static const struct resolve_case rfc3986_5_4_2[] = {
  /* RFC 2396 kept the extra .. segments in these four; RFC 3986 removes
   * them */
  { "RFC 3986 5.4.2", RFC3986_BASE, "../../../g", "http://a/g", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "../../../../g", "http://a/g", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "/./g", "http://a/g", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "/../g", "http://a/g", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g.", "http://a/b/c/g.", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, ".g", "http://a/b/c/.g", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g..", "http://a/b/c/g..", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "..g", "http://a/b/c/..g", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "./../g", "http://a/b/g", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "./g/.", "http://a/b/c/g/", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g/./h", "http://a/b/c/g/h", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g/../h", "http://a/b/c/h", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g;x=1/./y", "http://a/b/c/g;x=1/y", 0,
    NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g;x=1/../y", "http://a/b/c/y", 0, NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g?y/./x", "http://a/b/c/g?y/./x", 0,
    NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g?y/../x", "http://a/b/c/g?y/../x", 0,
    NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g#s/./x", "http://a/b/c/g#s/./x", 0,
    NULL },
  { "RFC 3986 5.4.2", RFC3986_BASE, "g#s/../x", "http://a/b/c/g#s/../x", 0,
    NULL },
  /* Strict parser result; RFC 3986 also allows http://a/b/c/g for backward
   * compatibility */
  { "RFC 3986 5.4.2", RFC3986_BASE, "http:g", "http:g", 0, NULL },
};

/* RFC 3986 6 Normalization and Comparison: resolution performs no syntax-
 * based normalization (Turtle 1.2 section 6.3) */
static const struct resolve_case rfc3986_6[] = {
  { "RFC 3986 6.2.2", "HTTP://A/B/c", "D", "HTTP://A/B/D", 0, NULL },
  { "RFC 3986 6.2.2", "http://a/%7Euser/x", "y", "http://a/%7Euser/y", 0,
    NULL },
  { "RFC 3986 6.2.3", "http://a:80/b", "%7e", "http://a:80/%7e", 0, NULL },
};


/* raptor file path normalization (not RFC 3986): used for file: URIs and
 * file names, where repeated slashes are a single separator and leading
 * .. segments of a relative path are kept. */
static const struct file_path_case file_paths[] = {
  { "/de//../xyz", "/xyz" },
  { "de//../xyz", "xyz" },
  { "x/..", "" },
  { "x/../y", "y" },
  { "../../x", "../../x" },
  { "../../../../x", "../../../../x" },
  { "../../../../../x", "../../../../../x" },
  { "../a/../b", "../b" },
  { "a/../../x", "../x" },
  { "a/b/../../../../x", "../../x" },
  { "../../a/b/../../../c", "../../../c" },
  { "a/../b/../c", "c" },
  { "../..", "../.." },
  { "a/../..", ".." },
  { "/a/../..", "/" },
  { "/..", "/" },
};


/* RFC 3986 7 Security Considerations: robustness against bad arguments */

static int
check_resolve_buffer_too_small(void)
{
  const unsigned char *base_uri = (const unsigned char*)"http://example.org/";
  const unsigned char *reference_uri = (const unsigned char*)"path";
  unsigned char buffer[64];
  size_t result;
  size_t full_len;

  full_len = raptor_uri_resolve_uri_reference(base_uri, reference_uri,
                                              buffer, sizeof(buffer));
  if(!full_len)
    return 1;

  /* Buffer sized exactly for payload with no room for NUL must fail */
  result = raptor_uri_resolve_uri_reference(base_uri, reference_uri,
                                            buffer, full_len);
  if(result != 0) {
    fprintf(stderr,
            "%s: resolve with buffer length %lu (exact payload) should fail\n",
            program, (unsigned long)full_len);
    return 1;
  }

  /* Buffer with room for NUL must succeed */
  result = raptor_uri_resolve_uri_reference(base_uri, reference_uri,
                                            buffer, full_len + 1);
  if(result != full_len || buffer[result] != '\0') {
    fprintf(stderr,
            "%s: resolve with buffer length %lu+1 FAILED\n",
            program, (unsigned long)full_len);
    return 1;
  }

  return 0;
}


static int
check_resolve_zero_length_buffer(void)
{
  unsigned char buffer[8];
  size_t result;

  result = raptor_uri_resolve_uri_reference((const unsigned char*)"http://a/",
                                            (const unsigned char*)"b",
                                            buffer, 0);
  if(result != 0) {
    fprintf(stderr,
            "%s: resolve with zero-length buffer should return 0\n", program);
    return 1;
  }

  return 0;
}


static int
check_resolve_null_buffer(void)
{
  size_t result;

  result = raptor_uri_resolve_uri_reference((const unsigned char*)"http://a/",
                                            (const unsigned char*)"b",
                                            NULL, 64);
  if(result != 0) {
    fprintf(stderr,
            "%s: resolve with NULL buffer should return 0\n", program);
    return 1;
  }

  return 0;
}


static int
check_resolve_null_base_fragment(void)
{
  unsigned char buffer[64];
  size_t result;

  result = raptor_uri_resolve_uri_reference(NULL,
                                            (const unsigned char*)"#frag",
                                            buffer, sizeof(buffer));
  if(result != 0) {
    fprintf(stderr,
            "%s: resolve #frag with NULL base should return 0\n", program);
    return 1;
  }

  result = raptor_uri_resolve_uri_reference(NULL,
                                            (const unsigned char*)"",
                                            buffer, sizeof(buffer));
  if(result != 0) {
    fprintf(stderr,
            "%s: resolve empty reference with NULL base should return 0\n",
            program);
    return 1;
  }

  return 0;
}


static int
check_detail_null(void)
{
  if(raptor_new_uri_detail(NULL)) {
    fprintf(stderr, "%s: raptor_new_uri_detail(NULL) should return NULL\n",
            program);
    return 1;
  }

  return 0;
}


static int
check_detail_to_string_overflow(void)
{
  raptor_uri_detail ud;
  size_t len_p = 99;
  unsigned char path[] = "path";
  unsigned char *rebuilt;

  memset(&ud, 0, sizeof(ud));
  ud.path = path;
  ud.path_len = (size_t)-1;

  rebuilt = raptor_uri_detail_to_string(&ud, &len_p);
  if(rebuilt) {
    fprintf(stderr,
            "%s: raptor_uri_detail_to_string should fail on overflow\n",
            program);
    RAPTOR_FREE(char*, rebuilt);
    return 1;
  }

  if(len_p != 99) {
    fprintf(stderr,
            "%s: raptor_uri_detail_to_string must not set len_p on failure\n",
            program);
    return 1;
  }

  return 0;
}


static int
check_detail_to_string_query_before_fragment(void)
{
  const unsigned char *uri =
    (const unsigned char*)"http://example.org/path?foo=1#bar";
  const char *expected = "http://example.org/path?foo=1#bar";
  raptor_uri_detail *ud;
  unsigned char *rebuilt;

  ud = raptor_new_uri_detail(uri);
  if(!ud || !ud->query || !ud->fragment) {
    fprintf(stderr,
            "%s: parse URI with query and fragment FAILED\n", program);
    if(ud)
      raptor_free_uri_detail(ud);
    return 1;
  }

  rebuilt = raptor_uri_detail_to_string(ud, NULL);
  raptor_free_uri_detail(ud);
  if(!rebuilt) {
    fprintf(stderr, "%s: raptor_uri_detail_to_string FAILED\n", program);
    return 1;
  }

  if(strcmp((const char*)rebuilt, expected)) {
    fprintf(stderr,
            "%s: raptor_uri_detail_to_string got '%s' expected '%s'\n",
            program, (const char*)rebuilt, expected);
    RAPTOR_FREE(char*, rebuilt);
    return 1;
  }

  RAPTOR_FREE(char*, rebuilt);
  return 0;
}


int
main(int argc, char *argv[])
{
  int failures = 0;
  size_t i;

  program = raptor_basename(argv[0]);

  /* RFC 3986 1.1.2, 3, 4.1 and Appendix B parsing, with 5.3 recomposition */
  for(i = 0; i < N_CASES(rfc3986_parse); i++)
    failures += check_parse_case(&rfc3986_parse[i]);

  failures += check_resolve_cases(rfc3986_4_2, N_CASES(rfc3986_4_2));
  failures += check_resolve_cases(rfc3986_5_2_1, N_CASES(rfc3986_5_2_1));
  failures += check_resolve_cases(rfc3986_5_2_2, N_CASES(rfc3986_5_2_2));
  failures += check_resolve_cases(rfc3986_5_2_3, N_CASES(rfc3986_5_2_3));

  for(i = 0; i < N_CASES(rfc3986_5_2_4_dots); i++)
    failures += check_dot_segment_case(&rfc3986_5_2_4_dots[i]);
  failures += check_resolve_cases(rfc3986_5_2_4, N_CASES(rfc3986_5_2_4));

  failures += check_resolve_cases(rfc3986_5_4_1, N_CASES(rfc3986_5_4_1));
  failures += check_resolve_cases(rfc3986_5_4_2, N_CASES(rfc3986_5_4_2));
  failures += check_resolve_cases(rfc3986_6, N_CASES(rfc3986_6));

  for(i = 0; i < N_CASES(file_paths); i++)
    failures += check_file_path_case(&file_paths[i]);

  /* RFC 3986 7 Security Considerations */
  failures += check_resolve_buffer_too_small();
  failures += check_resolve_zero_length_buffer();
  failures += check_resolve_null_buffer();
  failures += check_resolve_null_base_fragment();
  failures += check_detail_null();
  failures += check_detail_to_string_overflow();
  failures += check_detail_to_string_query_before_fragment();

  /* Exit status 0 or 1: a raw failure count could wrap to 0 or be 77,
   * which the automake test driver reports as a skip */
  return failures != 0;
}

#endif
