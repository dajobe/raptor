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
    result.path = ref->path;
    result.path_len = ref->path_len;
    goto resolve_end;
  }

  /* no - so now we have path (maybe with query, fragment) relative to base */
  result.authority = base->authority;
  result.authority_len = base->authority_len;
    

  if(ref->is_hierarchical ||
     (!base->is_hierarchical && !base->authority)) {
    /* if the reference path is absolute OR the base URI
     * is a non-hierarchical URI then just copy the reference path
     * to the result and normalize.  A base with an authority and an
     * empty path is hierarchical and is merged below (issue #100).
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
  } else if(ref->path) {
    /* RFC 3986 5.2.3: a base with an authority and an empty path
     * merges as "/" followed by the reference path, so add a missing
     * "/" base path - makes the base URI 1 character longer.  A
     * reference with no path keeps the empty base path. */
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
    /* If there is no reference path, copy the full base over */
    result.path_len = base->path_len;
    if(base->path)
      memcpy(path_buffer, base->path, result.path_len);
  } else {
    /** Otherwise copy base path up to previous / and append ref path */
    for(p = base->path + base->path_len - 1; p > base->path && *p != '/'; p--)
      ;

    if(p >= base->path) {
      result.path_len = p-base->path + 1;

      /* Found a /, copy everything before that to path_buffer */
      memcpy(path_buffer, base->path, result.path_len);
      path_buffer[result.path_len] = '\0';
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


static int
check_resolve(const char *base_uri, const char *reference_uri, 
              const char *result_uri)
{
  unsigned char buffer[1024];

  raptor_uri_resolve_uri_reference((const unsigned char*)base_uri,
                                   (const unsigned char*)reference_uri,
                                   buffer, sizeof(buffer));

  if(strcmp((const char*)buffer, result_uri)) {
      fprintf(stderr,
              "%s: raptor_uri_resolve_uri_reference(%s, %s) FAILED giving '%s' != '%s'\n",
              program, base_uri, reference_uri, 
              buffer, result_uri);
      return 1;
  }
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  fprintf(stderr,
          "%s: raptor_uri_resolve_uri_reference(%s, %s) OK giving '%s'\n",
          program, base_uri, reference_uri, 
          buffer);
#endif
  return 0;
}


static int
check_parses(const char *uri_string) {
  raptor_uri_detail* ud;
  ud = raptor_new_uri_detail((unsigned const char*)uri_string);
  if(!ud) {
      fprintf(stderr, "%s: raptor_new_uri_detail(%s) FAILED to parse\n",
              program, uri_string);
      return 1;
  }
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  fprintf(stderr, "%s: raptor_new_uri_detail(%s) OK\n",
          program, uri_string);
#endif
  raptor_free_uri_detail(ud);
  return 0;
}


static int
check_normalize(const char *path, const char *result_path)
{
  unsigned char buffer[1024];
  size_t len;

  strcpy((char*)buffer, path);
  len = raptor_uri_normalize_path(buffer, strlen(path));

  if(strcmp((const char*)buffer, result_path) ||
     len != strlen(result_path)) {
    fprintf(stderr,
            "%s: raptor_uri_normalize_path(%s) FAILED giving '%s' (%lu) != '%s'\n",
            program, path, buffer, (unsigned long)len, result_path);
    return 1;
  }
  return 0;
}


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
  const char *base_uri="http://example.org/bpath/cpath/d;p?querystr#frag";
  int failures = 0;

  program = raptor_basename(argv[0]);
  
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1
  fprintf(stderr, "%s: Using base URI '%s'\n", program, base_uri);
#endif

  /* Tests from RFC2396 Appendix C
   * and RFC3986 Section 5
   *
   * Modifications:
   *  - add 'path' when items are path components to make easier to read
   *  - use example.org instead of 'a' for the authority
   *  - results are against the base_uri above
   */

  /* Appendix C.1 / 5.4.1 Normal Examples */
  failures += check_resolve(base_uri, "g:h", "g:h");
  failures += check_resolve(base_uri, "gpath", "http://example.org/bpath/cpath/gpath");
  failures += check_resolve(base_uri, "./gpath", "http://example.org/bpath/cpath/gpath");
  failures += check_resolve(base_uri, "gpath/", "http://example.org/bpath/cpath/gpath/");
  failures += check_resolve(base_uri, "/gpath", "http://example.org/gpath");
  failures += check_resolve(base_uri, "//gpath", "http://gpath");
  failures += check_resolve(base_uri, "?y", "http://example.org/bpath/cpath/d;p?y");
  failures += check_resolve(base_uri, "gpath?y", "http://example.org/bpath/cpath/gpath?y");
  failures += check_resolve(base_uri, "#s", "http://example.org/bpath/cpath/d;p?querystr#s");
  failures += check_resolve(base_uri, "gpath#s", "http://example.org/bpath/cpath/gpath#s");
  failures += check_resolve(base_uri, "gpath?y#s", "http://example.org/bpath/cpath/gpath?y#s");
  failures += check_resolve(base_uri, ";x", "http://example.org/bpath/cpath/;x");
  failures += check_resolve(base_uri, "gpath;x", "http://example.org/bpath/cpath/gpath;x");
  failures += check_resolve(base_uri, "gpath;x?y#s", "http://example.org/bpath/cpath/gpath;x?y#s");
  failures += check_resolve(base_uri, ".", "http://example.org/bpath/cpath/");
  failures += check_resolve(base_uri, "./", "http://example.org/bpath/cpath/");
  failures += check_resolve(base_uri, "..", "http://example.org/bpath/");
  failures += check_resolve(base_uri, "../", "http://example.org/bpath/");
  failures += check_resolve(base_uri, "../gpath", "http://example.org/bpath/gpath");
  failures += check_resolve(base_uri, "../..", "http://example.org/");
  failures += check_resolve(base_uri, "../../", "http://example.org/");
  failures += check_resolve(base_uri, "../../gpath", "http://example.org/gpath");


  /* Appendix C.2 / 5.4.2 Abnormal Examples */
  failures += check_resolve(base_uri, "", "http://example.org/bpath/cpath/d;p?querystr"); /* This is a Normal Example in RFC 3986 */

  failures += check_resolve(base_uri, "../../../gpath", "http://example.org/gpath"); /* RFC 3986 changed the answer here */
  failures += check_resolve(base_uri, "../../../../gpath", "http://example.org/gpath"); /* RFC 3986 changed the answer here */

  failures += check_resolve(base_uri, "/./gpath", "http://example.org/gpath"); /* RFC 3986 changed the answer here */
  failures += check_resolve(base_uri, "/../gpath", "http://example.org/gpath"); /* RFC 3986 changed the answer here */
  failures += check_resolve(base_uri, "gpath.", "http://example.org/bpath/cpath/gpath.");
  failures += check_resolve(base_uri, ".gpath", "http://example.org/bpath/cpath/.gpath");
  failures += check_resolve(base_uri, "gpath..", "http://example.org/bpath/cpath/gpath..");
  failures += check_resolve(base_uri, "..gpath", "http://example.org/bpath/cpath/..gpath");

  failures += check_resolve(base_uri, "./../gpath", "http://example.org/bpath/gpath");
  failures += check_resolve(base_uri, "./gpath/.", "http://example.org/bpath/cpath/gpath/");
  failures += check_resolve(base_uri, "gpath/./hpath", "http://example.org/bpath/cpath/gpath/hpath");
  failures += check_resolve(base_uri, "gpath/../hpath", "http://example.org/bpath/cpath/hpath");
  failures += check_resolve(base_uri, "gpath;x = 1/./y", "http://example.org/bpath/cpath/gpath;x = 1/y");
  failures += check_resolve(base_uri, "gpath;x = 1/../y", "http://example.org/bpath/cpath/y");

  failures += check_resolve(base_uri, "gpath?y/./x", "http://example.org/bpath/cpath/gpath?y/./x");
  failures += check_resolve(base_uri, "gpath?y/../x", "http://example.org/bpath/cpath/gpath?y/../x");
  failures += check_resolve(base_uri, "gpath#s/./x", "http://example.org/bpath/cpath/gpath#s/./x");
  failures += check_resolve(base_uri, "gpath#s/../x", "http://example.org/bpath/cpath/gpath#s/../x");

  /* RFC 3986 makes this the strict answer but also allows
   *   http://example.org/bpath/cpath/gauthority
   * for backward compatibility
   */
  failures += check_resolve(base_uri, "http:gauthority", "http:gauthority");


  /* Examples from 1.3 */
  failures += check_parses("ftp://ftp.is.co.za/rfc/rfc1808.txt");
  failures += check_parses("gopher://spinaltap.micro.umn.edu/00/Weather/California/Los%20Angeles");
  failures += check_parses("http://www.math.uio.no/faq/compression-faq/part1.html");
  failures += check_parses("mailto:mduerst@ifi.unizh.ch");
  failures += check_parses("news:comp.infosystems.www.servers.unix");
  failures += check_parses("telnet://melvyl.ucop.edu/");
  failures += check_parses("");

  /* This is a not-crashing test */
  raptor_new_uri_detail(NULL);

  /* Extra checks not in RFC2396 */

  /* RDF xml:base check that fragments and query strings are removed */
  failures += check_resolve(base_uri, "gpath/../../../hpath", "http://example.org/hpath");

  /* RFC3986 changed the answer to this test
   *    Was "RDF xml:base check that extra ../ are not lost"
   *    with answer "http://example.org/../../../absfile"
   */
  failures += check_resolve("http://example.org/dir/file", "../../../absfile", "http://example.org/absfile");

  /* RDF xml:base check that an absolute URI replaces */
  failures += check_resolve("http://example.org/dir/file", "http://another.example.org/dir2/file2", "http://another.example.org/dir2/file2");

  /* base URI and relative URI with no absolute path works */
  failures += check_resolve("foo:", "not_scheme:blah", "foo:not_scheme:blah");

  /* Issue#000177 http://bugs.librdf.org/mantis/view.php?id=177 */
  failures += check_resolve("foo:1234", "9999", "foo:9999");

  /* RDFa 1.1 test 0114 */
  failures += check_resolve("http://example.org/file",
                            "?foo=bar../baz",
                            "http://example.org/file?foo=bar../baz");

  /* BUG 556 - http://bugs.librdf.org/mantis/view.php?id=556 */
  failures += check_resolve("http://example.com/folder1/folder2/",
                            "http://example.com/folder1/folder2/../folder1/../entity1",
                            "http://example.com/folder1/entity1");

  /* RFC3986 5.2.4: .. segments above the root are removed */
  failures += check_resolve("http://example.org/dir/file", "../..",
                            "http://example.org/");

  /* Empty URI path segments count when removing .. (issue #95). */
  failures += check_resolve("http://example.org//de//ghi", "../xyz", "http://example.org//de/xyz");
  failures += check_resolve("http://example.org//de//ghi", "..", "http://example.org//de/");
  failures += check_resolve("http://example.org//de//ghi", "../../xyz", "http://example.org//xyz");
  failures += check_resolve("http://example.org//de//ghi", "../../../xyz", "http://example.org/xyz");
  failures += check_resolve("http://example.org//de///ghi", "../../xyz", "http://example.org//de/xyz");
  failures += check_resolve("http://example.org//de//ghi", "../xyz?q#f", "http://example.org//de/xyz?q#f");
  failures += check_resolve("http://example.org/", "/de//../xyz", "http://example.org/de/xyz");
  failures += check_resolve("http://example.org/", "/.//.//..", "http://example.org//");
  failures += check_resolve("http://example.org/", "/a/.//./../..", "http://example.org/");

  /* Rootless URI paths retain the slash left by /.. removal. */
  failures += check_resolve("http://example.org/", "example:x//..//../..", "example:/");
  failures += check_resolve("http://example.org/", "example:x//..//../../y", "example:/y");
  failures += check_resolve("http://example.org/", "example:..//..//../x", "example:/x");
  failures += check_resolve("http://example.org/", "example:./..//..//..", "example:/");
  failures += check_resolve("http://example.org/", "example:x/..", "example:/");
  failures += check_resolve("http://example.org/", "example:x/../y?q#f", "example:/y?q#f");
  failures += check_resolve("http://example.org/", "example:..", "example:");
  failures += check_resolve("http://example.org/", "example:x//y", "example:x//y");

  /* A base with an authority and an empty path merges as "/" + the
   * reference path (RFC 3986 5.2.3, issue #100). */
  failures += check_resolve("http://a", "g", "http://a/g");
  failures += check_resolve("http://a", "./g/x", "http://a/g/x");
  failures += check_resolve("http://a", "x/y", "http://a/x/y");
  failures += check_resolve("http://a", "../g", "http://a/g");
  failures += check_resolve("http://a", "..", "http://a/");
  failures += check_resolve("http://a", ".", "http://a/");
  failures += check_resolve("http://a", "g?y#s", "http://a/g?y#s");
  failures += check_resolve("http://a?q", "g", "http://a/g");
  failures += check_resolve("file://", "g", "file:///g");
  /* References without a relative path are unchanged */
  failures += check_resolve("http://a", "?y", "http://a?y");
  failures += check_resolve("http://a?q", "#s", "http://a?q#s");
  failures += check_resolve("http://a", "/g", "http://a/g");
  failures += check_resolve("http://a", "//b/g", "http://b/g");
  failures += check_resolve("http://a/", "g", "http://a/g");
  /* Non-hierarchical bases without an authority are unchanged */
  failures += check_resolve("urn:x", "g", "urn:g");
  failures += check_resolve("urn:x", "#s", "urn:x#s");

  /* File paths still treat repeated slashes as a single separator. */
  failures += check_normalize("/de//../xyz", "/xyz");
  failures += check_normalize("de//../xyz", "xyz");
  failures += check_normalize("x/..", "");
  failures += check_normalize("x/../y", "y");

  /* Relative paths such as file: URI paths keep leading .. segments */
  failures += check_normalize("../../x", "../../x");
  failures += check_normalize("../../../../x", "../../../../x");
  failures += check_normalize("../../../../../x", "../../../../../x");
  failures += check_normalize("../a/../b", "../b");
  failures += check_normalize("a/../../x", "../x");
  failures += check_normalize("a/b/../../../../x", "../../x");
  failures += check_normalize("../../a/b/../../../c", "../../../c");
  failures += check_normalize("a/../b/../c", "c");
  failures += check_normalize("../..", "../..");
  failures += check_normalize("a/../..", "..");
  failures += check_normalize("/a/../..", "/");
  failures += check_normalize("/..", "/");

  failures += check_resolve_buffer_too_small();
  failures += check_resolve_zero_length_buffer();
  failures += check_resolve_null_buffer();
  failures += check_resolve_null_base_fragment();
  failures += check_detail_to_string_overflow();
  failures += check_detail_to_string_query_before_fragment();

  return failures;
}

#endif
