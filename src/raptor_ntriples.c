/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * raptor_ntriples.c - Raptor N-Triples parsing utilities
 *
 * Copyright (C) 2013, David Beckett http://www.dajobe.org/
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


#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#ifdef HAVE_ERRNO_H
#include <errno.h>
#endif
#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif
#include <limits.h>


/* Raptor includes */
#include "raptor2.h"
#include "raptor_internal.h"


/* These are for 7-bit ASCII and not locale-specific */
#define IS_ASCII_ALPHA(c) (((c) > 0x40 && (c) < 0x5B) || ((c) > 0x60 && (c) < 0x7B))
#define IS_ASCII_DIGIT(c) ((c) > 0x2F && (c) < 0x3A)
#define IS_ASCII_PRINT(c) ((c) > 0x1F && (c) < 0x7F)

typedef enum {
  RAPTOR_TERM_CLASS_URI,      /* ends on > */
  RAPTOR_TERM_CLASS_BNODEID,  /* ends on first non [A-Za-z][A-Za-z0-9]* */
  RAPTOR_TERM_CLASS_STRING,   /* ends on non-escaped " */
  RAPTOR_TERM_CLASS_LANGUAGE  /* ends on first non [a-zA-Z]+ ([-_][a-zA-Z0-9]+)* or after --ltr or --rtl */
} raptor_ntriples_term_class;


static int
raptor_ntriples_term_valid(unsigned char c, int position,
                           raptor_ntriples_term_class term_class)
{
  int result = 0;

  switch(term_class) {
    case RAPTOR_TERM_CLASS_URI:
      /* ends on > */
      result = (c > 0x20 && c != '<' && c != '>' && c != '"' &&
                c != '{' && c != '}' && c != '|' && c != '^' &&
                c != '`' && c != '\\');
      break;

    case RAPTOR_TERM_CLASS_BNODEID:
      /* ends on first non [A-Za-z0-9_:][-.A-Za-z0-9]* */
      result = IS_ASCII_ALPHA(c) || IS_ASCII_DIGIT(c) || c == '_' || c == ':';
      if(position)
        /* '.' is only allowed before the last character, which this
         * character-by-character check cannot see, so
         * raptor_ntriples_parse_term_internal() gives back any trailing
         * dots when the label ends. */
        result = (result || c == '-' || c == '.');
      break;

    case RAPTOR_TERM_CLASS_STRING:
      /* ends on " */
      result = (c != '"');
      break;

    case RAPTOR_TERM_CLASS_LANGUAGE:
      /* ends on first non [a-zA-Z]+ ([-_][a-zA-Z0-9]+)*
       * Accept _ as synonym / typo for -.
       */
      result = IS_ASCII_ALPHA(c);
      if(position)
        result = (result || IS_ASCII_DIGIT(c) || c == '-' || c == '_');
      break;

    default:
      RAPTOR_DEBUG2("Unknown N-Triples term class %u", term_class);
  }

  return result;
}


/*
 * raptor_ntriples_parse_term_internal:
 * @world: raptor world
 * @locator: locator object (in/out) (or NULL)
 * @start: pointer to starting character of string (in)
 * @dest: destination of string (in)
 * @lenp: pointer to length of string (in/out)
 * @dest_lenp: pointer to length of destination string (out)
 * @end_char: string ending character
 * @class: string class
 *
 * INTERNAL - Parse an N-Triples term with escapes.
 *
 * Relies that @dest is long enough; it need only be as large as the
 * input string @start since when UTF-8 encoding, the escapes are
 * removed and the result is always less than or equal to length of
 * input.
 *
 * N-Triples strings / URIs are written in ASCII at present;
 * characters outside the printable ASCII range are discarded with a
 * warning.  See the grammar for full details of the allowed ranges.
 *
 * UTF-8 and the \u and \U esapes are both allowed.
 *
 * URIs may not have \t \b \n \r \f or raw ' ' or \u0020 or \u003C or \u003E
 *
 * Return value: Non 0 on failure
 **/
static int
raptor_ntriples_parse_term_internal(raptor_world* world,
                                    raptor_locator* locator,
                                    const unsigned char **start,
                                    unsigned char *dest,
                                    size_t *lenp, size_t *dest_lenp,
                                    char end_char,
                                    raptor_ntriples_term_class term_class)
{
  const unsigned char *p = *start;
  unsigned char *dest_start = dest;
  unsigned char c = '\0';
  size_t ulen = 0;
  unsigned long unichar = 0;
  unsigned int position = 0;
  int end_char_seen = 0;
  int language_has_subtag = 0;
  int language_subtag_start = 0;
  /* raw '.' characters at the end of a blank node label so far */
  unsigned int bnode_trailing_dots = 0;
  char quoted[RAPTOR_UNICODE_QUOTE_SIZE];

  /* find end of string, fixing backslashed characters on the way */
  while(*lenp > 0) {
    int unichar_width;

    c = *p;

    p++;
    (*lenp)--;
    if(locator) {
      locator->column++;
      locator->byte++;
    }

    if(c > 0x7f && term_class == RAPTOR_TERM_CLASS_LANGUAGE) {
      raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                 "Invalid non-ASCII character in language tag.");
      return 1;
    }

    if(c > 0x7f) {
      /* just copy the UTF-8 bytes through */
      int unichar_len;
      unichar_len = raptor_unicode_utf8_string_get_char(p - 1, 1 + *lenp, NULL);
      if(unichar_len < 0 || RAPTOR_GOOD_CAST(size_t, unichar_len) > *lenp) {
        raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                   "UTF-8 encoding error at character %d (0x%02X) found.",
                                   c, RAPTOR_GOOD_CAST(unsigned int, c));
        /* UTF-8 encoding had an error or ended in the middle of a string */
        return 1;
      }
      memmove(dest, p-1, unichar_len);
      dest += unichar_len;
      bnode_trailing_dots = 0;

      unichar_len--; /* p, *lenp were moved on by 1 earlier */

      p += unichar_len;
      (*lenp) -= unichar_len;
      if(locator) {
        locator->column += unichar_len;
        locator->byte += unichar_len;
      }
      continue;
    }

    if(c != '\\') {
      /* finish at non-backslashed end_char */
      if(end_char && c == end_char) {
        end_char_seen = 1;
        break;
      }

      /* An RDF 1.2 initial text direction, "--ltr" or "--rtl", ends a
       * language tag.  A literal term has no direction of its own, so it
       * stays in the language string as it was written. */
      if(term_class == RAPTOR_TERM_CLASS_LANGUAGE && c == '-' &&
         language_subtag_start && dest[-1] == '-' && *lenp >= 3 &&
         (!memcmp(p, "ltr", 3) || !memcmp(p, "rtl", 3)) &&
         (*lenp == 3 ||
          !raptor_ntriples_term_valid(p[3], 1, RAPTOR_TERM_CLASS_LANGUAGE))) {
        *dest++ = c;
        /* dest is behind p in the same buffer */
        memmove(dest, p, 3);
        dest += 3;
        p += 3;
        (*lenp) -= 3;
        if(locator) {
          locator->column += 3;
          locator->byte += 3;
        }
        language_subtag_start = 0;
        break;
      }

      if(!raptor_ntriples_term_valid(c, position, term_class) ||
         (term_class == RAPTOR_TERM_CLASS_LANGUAGE &&
          ((language_subtag_start && (c == '-' || c == '_')) ||
           (!language_has_subtag && IS_ASCII_DIGIT(c))))) {
        if(end_char) {
          /* end char was expected, so finding an invalid thing is an error */
          raptor_unicode_quote_char(p - 1, 1 + *lenp, quoted);
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Missing terminating '%c' (found '%s')", end_char, quoted);
          return 1;
        } else {
          /* it's the end - so rewind 1 to save next char */
          p--;
          (*lenp)++;
          if(locator) {
            locator->column--;
            locator->byte--;
          }
          break;
        }
      }

      /* N-Triples and N-Quads historically lowercase language tags here.
       * Other parsers and the shared literal constructor preserve case. */
      if(term_class == RAPTOR_TERM_CLASS_LANGUAGE && c >= 'A' && c <= 'Z')
        c = RAPTOR_GOOD_CAST(unsigned char, c + ('a' - 'A'));
      *dest++ = c;
      if(term_class == RAPTOR_TERM_CLASS_BNODEID)
        bnode_trailing_dots = (c == '.') ? bnode_trailing_dots + 1 : 0;
      if(term_class == RAPTOR_TERM_CLASS_LANGUAGE) {
        if(c == '-' || c == '_')
          language_has_subtag = 1;
        language_subtag_start = (c == '-' || c == '_');
      }
      position++;
      continue;
    }

    if(!*lenp) {
      raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "\\ at end of input.");
      return 1;
    }

    c = *p;

    p++;
    (*lenp)--;
    if(locator) {
      locator->column++;
      locator->byte++;
    }

    /* Raptor 2.0.16 wrote a backslash in an IRI as two backslashes.
     * Accept those dumps as well as the standard Unicode escapes. */
    if(term_class == RAPTOR_TERM_CLASS_URI &&
       c != 'u' && c != 'U' && c != '\\') {
      raptor_unicode_quote_char(p - 1, 1 + *lenp, quoted);
      raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                 "URI error - illegal escape '\\%s'.",
                                 quoted);
      return 1;
    }

    /* Language tags are plain [a-zA-Z0-9] with -/_ separators and no
     * escapes; an escape here could smuggle characters past the
     * language tag grammar */
    if(term_class == RAPTOR_TERM_CLASS_LANGUAGE) {
      raptor_unicode_quote_char(p - 1, 1 + *lenp, quoted);
      raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                 "Language tag error - illegal escape '\\%s'.",
                                 quoted);
      return 1;
    }

    switch(c) {
      case '"':
      case '\'':
      case '\\':
        *dest++ = c;
        break;
      case 'b':
      case 'f':
      case 'n':
      case 'r':
      case 't':
        if(term_class == RAPTOR_TERM_CLASS_URI) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "URI error - illegal URI escape '\\%c'.", c);
          return 1;
        }

        if(c == 'b')
          *dest++ = '\b';
        else if(c == 'f')
          *dest++ = '\f';
        else if(c == 'n')
          *dest++ = '\n';
        else if(c == 'r')
          *dest++ = '\r';
        else /* 't' */
          *dest++ = '\t';
        break;
      case '<':
      case '>':
      case '{':
      case '}':
      case '|':
      case '^':
      case '`':
        /* Turtle 2013 allows these in URIs (as well as \" and \' and \\) */
        *dest++ = c;
        break;

      case 'u':
      case 'U':
        ulen = (c == 'u') ? 4 : 8;

        if(*lenp < ulen) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "%c over end of input.", c);
          return 1;
        }

        if(1) {
          unsigned int ii;
          int n;

          for(ii = 0; ii < ulen; ii++) {
            char cc = p[ii];
            if(!isxdigit(RAPTOR_GOOD_CAST(unsigned char, cc))) {
              raptor_unicode_quote_char(p + ii, *lenp - ii, quoted);
              raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                         "Illegal hex digit '%s' in Unicode escape '\\%c'.",
                                         quoted, c);
              return 1;
            }
          }

          n = sscanf((const char*)p, ((ulen == 4) ? "%04lx" : "%08lx"), &unichar);
          if(n != 1) {
            raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                       "Illegal Unicode escape '\\%c%.*s'.",
                                       c, RAPTOR_GOOD_CAST(int, ulen), p);
            return 1;
          }
        }

        p += ulen;
        (*lenp) -= ulen;
        if(locator) {
          locator->column += RAPTOR_GOOD_CAST(int, ulen);
          locator->byte += RAPTOR_GOOD_CAST(int, ulen);
        }

        if(term_class == RAPTOR_TERM_CLASS_URI &&
           (unichar == 0x0020 || unichar == 0x003C || unichar == 0x003E)) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "URI error - illegal Unicode escape \\u%04lX in URI.", unichar);
          return 1;
        }

        if(unichar > raptor_unicode_max_codepoint) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Illegal Unicode character with code point #x%lX (max #x%lX).", unichar, raptor_unicode_max_codepoint);
          return 1;
        }

        unichar_width = raptor_unicode_utf8_string_put_char(unichar, dest, 4);
        if(unichar_width < 0) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Illegal Unicode character with code point #x%lX.", unichar);
          return 1;
        }

        /* The destination length is set here to 4 since we know that in
         * all cases, the UTF-8 encoded output sequence is always shorter
         * than the input sequence, and the buffer is edited in place.
         *   \uXXXX: 6 bytes input - UTF-8 max 3 bytes output
         *   \uXXXXXXXX: 10 bytes input - UTF-8 max 4 bytes output
         */
        dest += (int)unichar_width;
        break;

      default:
        raptor_unicode_quote_char(p - 1, 1 + *lenp, quoted);
        raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                   "Illegal string escape '\\%s'.", quoted);
        return 1;
    }

    bnode_trailing_dots = 0;
    position++;
  } /* end while */

  /* A blank node label cannot end in '.', so give any trailing dots back
   * to the input, where the last one usually ends the statement.  The
   * label can end at the end of the input, as in "_:b1." at the end of
   * a line, so this is checked after the loop. */
  if(bnode_trailing_dots) {
    dest -= bnode_trailing_dots;
    p -= bnode_trailing_dots;
    *lenp += bnode_trailing_dots;
    if(locator) {
      locator->column -= RAPTOR_GOOD_CAST(int, bnode_trailing_dots);
      locator->byte -= RAPTOR_GOOD_CAST(int, bnode_trailing_dots);
    }
  }

  if(term_class == RAPTOR_TERM_CLASS_LANGUAGE && language_subtag_start) {
    raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                               "Invalid language tag ending in a separator.");
    return 1;
  }


  if(end_char && !end_char_seen) {
    raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Missing terminating '%c' before end of input.", end_char);
    return 1;
  }

  /* terminate dest, can be shorter than source */
  *dest = '\0';

  /* Escapes can shorten the input and decoded strings can contain NUL, so
   * calculate the decoded byte length from the destination pointers. */
  if(dest_lenp)
    *dest_lenp = dest - dest_start;

  *start = p;

  return 0;
}


static int
raptor_parse_turtle_term_internal(raptor_world* world,
                                  raptor_locator* locator,
                                  const unsigned char **start,
                                  unsigned char *dest,
                                  size_t *len_p, size_t *dest_lenp,
                                  raptor_uri** datatype_uri_p)
{
  const unsigned char *p = *start;
  /* 0 = xsd:integer; 1= xsd:decimal; 2= xsd:double */
  short dtype = 0;
  int have_digit = 0;

  while(*len_p > 0) {
    unsigned char c = *p;

    if(c >= '0' && c <= '9')
      have_digit = 1;
    else if(c == '+' || c == '-') {
      /* A sign can only start the number or its exponent. */
      if(p != *start && p[-1] != 'e' && p[-1] != 'E')
        break;
    } else if(c == '.' && dtype == 0)
      dtype = 1;
    else if((c == 'e' || c == 'E') && dtype != 2 && have_digit) {
      dtype = 2;
      have_digit = 0;
    } else
      break;

    p++;
    (*len_p)--;
    if(locator) {
      locator->column++;
      locator->byte++;
    }

    *dest++ = c;
  }

  /* Both the mantissa and any exponent need digits.  A decimal point
   * without following digits is only allowed before an exponent. */
  if(!have_digit || p[-1] == '.')
    return 1;

  *dest = '\0';

  if(dest_lenp)
    *dest_lenp = p - *start;

  *start = p;

  if(dtype == 0)
    *datatype_uri_p = raptor_uri_copy(world->xsd_integer_uri);
  else if (dtype == 1)
    *datatype_uri_p = raptor_uri_copy(world->xsd_decimal_uri);
  else
    *datatype_uri_p = raptor_uri_copy(world->xsd_double_uri);

  return 0;
}


/* Whether a URI is longer than raptor_new_uri() accepts.  Apart from this
 * it rejects only an empty URI, which is not absolute, so once both have
 * been checked it can fail only on an allocation. */
static int
raptor_ntriples_uri_too_long(const unsigned char* uri_string)
{
  return strlen((const char*)uri_string) > UINT_MAX;
}


/*
 * raptor_ntriples_parse_term:
 * @world: raptor world
 * @locator: raptor locator (in/out) (or NULL)
 * @string: string input (in)
 * @len_p: pointer to length of @string (in/out)
 * @term_p: pointer to store term (out)
 * @allow_turtle: non-0 to allow Turtle forms such as integers, boolean
 *
 * INTERNAL - Parse an N-Triples string into a #raptor_term
 *
 * The @len_p destination and @locator fields are modified as parsing
 * proceeds to be used in error messages.  The final value is written
 * into the #raptor_term pointed at by @term_p
 *
 * There are two ways to fail.  If @string is not a valid term, this logs
 * the syntax error and returns 0.  If an allocation fails, this returns
 * the number of bytes processed, sets @term_p to NULL and logs nothing,
 * since nothing is wrong with the input.
 *
 * Return value: number of bytes processed or 0 if the input is invalid.
 * The term was made only if @term_p is also not NULL.
 */
size_t
raptor_ntriples_parse_term(raptor_world* world, raptor_locator* locator,
                           unsigned char *string, size_t *len_p,
                           raptor_term** term_p, int allow_turtle)
{
  unsigned char *p = string;
  unsigned char *dest;
  size_t term_length = 0;

  *term_p = NULL;

  switch(*p) {
    case '<':
      dest = p;

      p++;
      (*len_p)--;
      if(locator) {
        locator->column++;
        locator->byte++;
      }

      if(raptor_ntriples_parse_term_internal(world, locator,
                                             (const unsigned char**)&p,
                                             dest, len_p, &term_length,
                                             '>', RAPTOR_TERM_CLASS_URI)) {
        goto fail;
      }

      if(1) {
        raptor_uri *uri;

        if(raptor_uri_uri_string_is_absolute(dest) <= 0) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "URI '%s' is not absolute.", dest);
          goto fail;
        }

        if(raptor_ntriples_uri_too_long(dest)) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Could not create URI for '%s'", (const char *)dest);
          goto fail;
        }

        uri = raptor_new_uri(world, dest);
        if(!uri)
          /* allocation failure */
          break;

        *term_p = raptor_new_term_from_uri(world, uri);
        raptor_free_uri(uri);
      }
      break;

    case '-':
    case '+':
    case '0':
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9':
      if(allow_turtle) {
        raptor_uri* datatype_uri = NULL;

        dest = p;

        if(raptor_parse_turtle_term_internal(world, locator,
                                             (const unsigned char**)&p,
                                             dest, len_p, &term_length,
                                             &datatype_uri)) {
          goto fail;
        }

        *term_p = raptor_new_term_from_literal(world,
                                               dest,
                                               datatype_uri,
                                               NULL /* language */);
        raptor_free_uri(datatype_uri);
      } else
        goto fail;
      break;

    case '"':
      dest = p;

      p++;
      (*len_p)--;
      if(locator) {
        locator->column++;
        locator->byte++;
      }

      if(raptor_ntriples_parse_term_internal(world, locator,
                                             (const unsigned char**)&p,
                                             dest, len_p, &term_length,
                                             '"', RAPTOR_TERM_CLASS_STRING)) {
        goto fail;
      }

      if(1) {
        unsigned char *object_literal_language = NULL;
        unsigned char *object_literal_datatype = NULL;
        raptor_uri* datatype_uri = NULL;
        size_t lang_len = 0;

        if(*len_p && *p == '@') {
          object_literal_language = p;

          /* Skip - */
          p++;
          (*len_p)--;
          if(locator) {
            locator->column++;
            locator->byte++;
          }

          if(!*len_p) {
            raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Missing language after \"string\"-");
            goto fail;
          }

          if(raptor_ntriples_parse_term_internal(world, locator,
                                  (const unsigned char**)&p,
                                  object_literal_language, len_p, &lang_len,
                                  '\0', RAPTOR_TERM_CLASS_LANGUAGE)) {
            goto fail;
          }

          if(!lang_len || lang_len > 255) {
            raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Invalid language tag at @%s", p);
            goto fail;
          }

        }

        if(*len_p > 1 && *p == '^' && p[1] == '^') {
          if(object_literal_language) {
            raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator,
                                       "Literal cannot have both a language tag and an explicit datatype");
            goto fail;
          }

          object_literal_datatype = p;

          /* Skip ^^ */
          p += 2;
          *len_p -= 2;
          if(locator) {
            locator->column += 2;
            locator->byte += 2;
          }

          if(!*len_p || (*len_p && *p != '<')) {
            raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Missing datatype URI-ref in\"string\"^^<URI-ref> after ^^");
            goto fail;
          }

          p++;
          (*len_p)--;
          if(locator) {
            locator->column++;
            locator->byte++;
          }

          if(raptor_ntriples_parse_term_internal(world, locator,
                                  (const unsigned char**)&p,
                                  object_literal_datatype, len_p, NULL,
                                  '>', RAPTOR_TERM_CLASS_URI)) {
            goto fail;
          }

          if(raptor_uri_uri_string_is_absolute(object_literal_datatype) <= 0) {
            raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Datatype URI '%s' is not absolute.", object_literal_datatype);
            goto fail;
          }

        }

        if(object_literal_datatype) {
          if(raptor_ntriples_uri_too_long(object_literal_datatype)) {
            raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Could not create literal datatype uri '%s'", object_literal_datatype);
            goto fail;
          }

          datatype_uri = raptor_new_uri(world,
                                        object_literal_datatype);
          if(!datatype_uri)
            /* allocation failure */
            break;
        }

        *term_p = raptor_new_term_from_counted_literal(world,
                                                       dest, term_length,
                                                       datatype_uri,
                                                       object_literal_language,
                                                       object_literal_language ?
                                                       (unsigned char)lang_len : 0);
        if(datatype_uri)
          raptor_free_uri(datatype_uri);
      }

      break;


      case '_':
        /* store where _ was */
        dest = p;

        p++;
        (*len_p)--;
        if(locator) {
          locator->column++;
          locator->byte++;
        }

        if(!*len_p || (*len_p > 0 && *p != ':')) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Illegal bNodeID - _ not followed by :");
          goto fail;
        }

        /* Found ':' - move on */

        p++;
        (*len_p)--;
        if(locator) {
          locator->column++;
          locator->byte++;
        }

        if(raptor_ntriples_parse_term_internal(world, locator,
                                               (const unsigned char**)&p,
                                               dest, len_p, &term_length,
                                               '\0',
                                               RAPTOR_TERM_CLASS_BNODEID)) {
          goto fail;
        }

        if(!term_length) {
          raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, locator, "Bad or missing bNodeID after _:");
          goto fail;
        }

        *term_p = raptor_new_term_from_blank(world, dest);

        break;

      default:
        RAPTOR_DEBUG2("Unknown term type '%c'", *p);
        goto fail;
    }

  return p - string;

  fail:
  return 0;
}
