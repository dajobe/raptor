/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue190.c - Raptor test for GitHub issue 190
 * Syntax error message quotes one byte of a non-ASCII character
 *
 * An error message that quotes a character of the input has all of it,
 * or an escaped byte such as \xC3 where the input is not valid UTF-8, so
 * that the message is always valid UTF-8.
 *
 * Each input is parsed in one chunk, one byte at a time and split in two
 * at every byte, and must always give the same single error.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#include "raptor2.h"
#include "raptor_internal.h"

#if defined(RAPTOR_PARSER_TURTLE) || defined(RAPTOR_PARSER_TRIG)
/* turtle_common.h needs the generated parser header */
RAPTOR_EXTERN_C
RAPTOR_INTERNAL_API size_t raptor_turtle_expand_qname_escapes(unsigned char *name, size_t len, raptor_simple_message_handler error_handler, void *error_data);
#endif

#if defined(RAPTOR_PARSER_TURTLE) || defined(RAPTOR_PARSER_TRIG) || \
    defined(RAPTOR_PARSER_NTRIPLES) || defined(RAPTOR_PARSER_NQUADS)
#define BUFFER_SIZE 512

typedef struct {
  /* bytes to put in the input */
  const char *bytes;
  size_t length;
  /* how a message shows the first of them, or NULL if as they are */
  const char *escaped;
} test_char;

#define VALID(bytes) { bytes, sizeof(bytes) - 1, NULL }
#define INVALID(bytes, escaped) { bytes, sizeof(bytes) - 1, escaped }

static const test_char chars[] = {
  VALID("q"),
  VALID("\xc3\xa9"),            /* U+00E9 */
  VALID("\xe2\x82\xac"),        /* U+20AC */
  VALID("\xef\xbf\xbe"),        /* U+FFFE */
  VALID("\xf0\x9f\x98\x80"),    /* U+1F600 */
  /* truncated */
  INVALID("\xc3", "\\xC3"),
  INVALID("\xe2\x82", "\\xE2"),
  INVALID("\xf0\x9f\x98", "\\xF0"),
  /* never valid, or not at the start of a character */
  INVALID("\xff", "\\xFF"),
  INVALID("\xa9", "\\xA9"),
  /* overlong */
  INVALID("\xc0\x80", "\\xC0"),
  INVALID("\xe0\x80\x80", "\\xE0"),
  INVALID("\xf8\x80\x8f\xbf\xbe", "\\xF8"),
  /* a surrogate, and above U+10FFFF */
  INVALID("\xed\xa0\x80", "\\xED"),
  INVALID("\xf4\x90\x80\x80", "\\xF4")
};

/* Special characters in an expected message */
#define SHOWN "\001"   /* the character, or its first byte escaped */
#define BYTE "\002"    /* the first byte in hex */
#define TEXT "\003"    /* the character and more input up to END, which */
#define END "\004"     /* are left out if the character is not valid */

typedef struct {
  /* input before and after the character */
  const char *before;
  const char *after;
  const char *message;
} test_case;

#if defined(RAPTOR_PARSER_TURTLE) || defined(RAPTOR_PARSER_TRIG)
static const test_case turtle_cases[] = {
  { "<a> <b> ", " .\n", "syntax error at '" SHOWN "'" },
  { "<a> <b> ", "", "syntax error at '" SHOWN "'" },
  { "<a> <b> ", "<c> .\n", "syntax error at '" SHOWN "'" },
  { "@prefix ", " <c> .\n", "syntax error at '" SHOWN "'" },
  { "PREFIX ", "", "syntax error at '" SHOWN "'" },
  { "<a> <b> \"\\", "\" .\n",
    "Turtle string error - illegal escape \\" SHOWN " (#x" BYTE ") in \"\\"
    TEXT "\"" END "\"" },
  { "<a> <b> '''\\", "z''' .\n",
    "Turtle string error - illegal escape \\" SHOWN " (#x" BYTE ") in \"\\"
    TEXT "z" END "\"" },
  { "<a> <b> \"\"\"\\", "z\"\"\" .\n",
    "Turtle string error - illegal escape \\" SHOWN " (#x" BYTE ") in \"\\"
    TEXT "z" END "\"" },
  { "<a> <b> \"\\u12", "00\" .\n",
    "Turtle string error - illegal hex digit " SHOWN
    " in Unicode escape 'u12" TEXT "00\"" END "...'" }
};

/* Escapes that the lexer does not let through to the functions that
 * decode them.  The label and the character are put in the message. */
static const test_case escape_cases[] = {
  { "a\\", "z",
    "illegal escape \\" SHOWN " (#x" BYTE ") in \"a\\" TEXT "z" END "\"" },
  { "a\\u12", "00",
    "illegal hex digit " SHOWN " in Unicode escape 'u12" TEXT "00" END "...'" }
};
#endif

#define TRIPLE "<http://a/> <http://b/> "

#if defined(RAPTOR_PARSER_NTRIPLES) || defined(RAPTOR_PARSER_NQUADS)
static const test_case ntriples_cases[] = {
  { "", " <http://b/> <http://c/> .\n",
    "Saw '" SHOWN "', expected subject term <URIref> or _:bnodeID" },
  { "<http://a/> ", " <http://c/> .\n",
    "Saw '" SHOWN "', expected predict term <URIref>" },
  { TRIPLE, " .\n",
    "Saw '" SHOWN "', expected object term <URIref>, _:bnodeID or \"literal\"" },
  { TRIPLE, "",
    "Saw '" SHOWN "', expected object term <URIref>, _:bnodeID or \"literal\"" },
  { TRIPLE "<http://c/\\", "> .\n",
    "URI error - illegal escape '\\" SHOWN "'." },
  { TRIPLE "\"\\", "\" .\n",
    "Illegal string escape '\\" SHOWN "'." },
  { TRIPLE "\"\\", "",
    "Illegal string escape '\\" SHOWN "'." },
  { TRIPLE "\"x\"@en\\", " .\n",
    "Language tag error - illegal escape '\\" SHOWN "'." },
  { TRIPLE "\"\\u12", "00\" .\n",
    "Illegal hex digit '" SHOWN "' in Unicode escape '\\u'." },
  { TRIPLE "\"\\U0000123", "",
    "Illegal hex digit '" SHOWN "' in Unicode escape '\\U'." }
};
#endif

#ifdef RAPTOR_PARSER_NQUADS
static const test_case nquads_cases[] = {
  { TRIPLE "<http://c/> ", " .\n",
    "Saw '" SHOWN "', expected Graph term <URIref>, _:bnodeID" }
};
#endif

typedef struct {
  char message[BUFFER_SIZE];
  int errors;
  int invalid;
} result;


/* Check UTF-8 strictly, without using the code that is being tested */
static int
is_utf8(const char *string)
{
  const unsigned char *s = (const unsigned char*)string;

  while(*s) {
    unsigned char c = *s++;
    unsigned char low = 0x80;
    unsigned char high = 0xbf;
    int more;

    if(c < 0x80)
      more = 0;
    else if(c >= 0xc2 && c <= 0xdf)
      more = 1;
    else if(c >= 0xe0 && c <= 0xef)
      more = 2;
    else if(c >= 0xf0 && c <= 0xf4)
      more = 3;
    else
      return 0;

    if(c == 0xe0)
      low = 0xa0;
    else if(c == 0xed)
      high = 0x9f;
    else if(c == 0xf0)
      low = 0x90;
    else if(c == 0xf4)
      high = 0x8f;

    for(; more; more--) {
      if(*s < low || *s > high)
        return 0;
      low = 0x80;
      high = 0xbf;
      s++;
    }
  }
  return 1;
}


static void
add_message(result *r, const char *text)
{
  if(!r->errors++)
    raptor_snprintf(r->message, sizeof(r->message), "%s", text);
  if(!is_utf8(text))
    r->invalid++;
}


static void
log_handler(void *user_data, raptor_log_message *message)
{
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR)
    add_message((result*)user_data, message->text);
}


/* Write the message expected for a character */
static void
expected_message(char *buffer, const char *message, const test_char *c)
{
  static const char hex_digits[] = "0123456789ABCDEF";
  unsigned char first = (unsigned char)c->bytes[0];
  int skip = 0;

  for(; *message; message++) {
    if(*message == *END)
      skip = 0;
    else if(skip)
      continue;
    else if(*message == *BYTE) {
      *buffer++ = hex_digits[first >> 4];
      *buffer++ = hex_digits[first & 0x0f];
    } else if(*message == *TEXT && c->escaped)
      skip = 1;
    else if(*message == *SHOWN && c->escaped) {
      strcpy(buffer, c->escaped);
      buffer += strlen(c->escaped);
    } else if(*message == *SHOWN || *message == *TEXT) {
      memcpy(buffer, c->bytes, c->length);
      buffer += c->length;
    } else
      *buffer++ = *message;
  }
  *buffer = '\0';
}


static size_t
make_input(char *buffer, const test_case *test, const test_char *c)
{
  size_t before = strlen(test->before);
  size_t after = strlen(test->after);

  memcpy(buffer, test->before, before);
  memcpy(buffer + before, c->bytes, c->length);
  memcpy(buffer + before + c->length, test->after, after + 1);
  return before + c->length + after;
}


static int
check_result(const result *r, const char *label, const char *input,
             const char *expected)
{
  if(r->errors == 1 && !r->invalid && !strcmp(r->message, expected))
    return 0;

  fprintf(stderr, "%s: %s\n  %d errors, %d not valid UTF-8, the first is\n"
          "  %s\n  expected\n  %s\n",
          label, input, r->errors, r->invalid, r->message, expected);
  return 1;
}


/* Parse with a first chunk of SPLIT bytes and then the rest, which is
 * empty if SPLIT is LEN, or one byte at a time if SPLIT is more. */
static int
parse(raptor_parser *parser, raptor_uri *base, const char *input, size_t len,
      size_t split)
{
  const unsigned char *s = (const unsigned char*)input;
  int rc = raptor_parser_parse_start(parser, base);

  if(split > len) {
    for(; !rc && len; s++, len--)
      rc = raptor_parser_parse_chunk(parser, s, 1, len == 1);
    return rc;
  }

  if(!rc && split)
    rc = raptor_parser_parse_chunk(parser, s, split, 0);
  if(!rc)
    rc = raptor_parser_parse_chunk(parser, s + split, len - split, 1);
  return rc;
}


static int
check_syntax(raptor_world *world, raptor_uri *base, const char *syntax,
             const test_case *tests, size_t count, int fails)
{
  raptor_parser *parser;
  result r;
  char input[BUFFER_SIZE];
  char expected[BUFFER_SIZE];
  size_t i, j, len, split;
  int failures = 0;

  if(!raptor_world_is_parser_name(world, syntax))
    return 0;

  parser = raptor_new_parser(world, syntax);
  if(!parser) {
    fprintf(stderr, "%s: failed to create parser\n", syntax);
    return 1;
  }
  raptor_world_set_log_handler(world, &r, log_handler);

  for(i = 0; i < count; i++) {
    for(j = 0; j < sizeof(chars) / sizeof(chars[0]); j++) {
      len = make_input(input, &tests[i], &chars[j]);
      expected_message(expected, tests[i].message, &chars[j]);

      for(split = 0; split <= len + 1; split++) {
        int rc;

        memset(&r, 0, sizeof(r));
        rc = parse(parser, base, input, len, split);
        if(check_result(&r, syntax, input, expected) || !rc != !fails) {
          fprintf(stderr, "  split at %u of %u, returned %d\n",
                  (unsigned int)split, (unsigned int)len, rc);
          failures++;
          break;
        }
      }
    }
  }

  raptor_world_set_log_handler(world, NULL, NULL);
  raptor_free_parser(parser);
  return failures;
}

#define CHECK_SYNTAX(syntax, tests, fails) \
  check_syntax(world, base, syntax, tests, sizeof(tests) / sizeof(tests[0]), \
               fails)


#if defined(RAPTOR_PARSER_NTRIPLES) || defined(RAPTOR_PARSER_NQUADS)
/* A NUL does not cut the message short */
static int
check_nul(raptor_world *world, raptor_uri *base, const char *syntax)
{
  static const char object[] = TRIPLE "\0 .\n";
  static const char iri[] = "<http://a/\0> <http://b/> <http://c/> .\n";
  static const struct {
    const char *input;
    size_t length;
    const char *message;
  } tests[] = {
    { object, sizeof(object) - 1,
      "Saw '\\x00', expected object term <URIref>, _:bnodeID or \"literal\"" },
    { iri, sizeof(iri) - 1, "Missing terminating '>' (found '\\x00')" }
  };
  raptor_parser *parser;
  result r;
  size_t i, split;
  int failures = 0;

  if(!raptor_world_is_parser_name(world, syntax))
    return 0;
  parser = raptor_new_parser(world, syntax);
  if(!parser)
    return 1;

  raptor_world_set_log_handler(world, &r, log_handler);
  for(i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
    for(split = 0; split <= tests[i].length + 1; split++) {
      int rc;

      memset(&r, 0, sizeof(r));
      rc = parse(parser, base, tests[i].input, tests[i].length, split);
      if(check_result(&r, syntax, "NUL", tests[i].message) || rc) {
        fprintf(stderr, "  split at %u, returned %d\n", (unsigned int)split,
                rc);
        failures++;
        break;
      }
    }
  }
  raptor_world_set_log_handler(world, NULL, NULL);
  raptor_free_parser(parser);
  return failures;
}
#endif


#if defined(RAPTOR_PARSER_TURTLE) || defined(RAPTOR_PARSER_TRIG)
static void RAPTOR_PRINTF_FORMAT(2, 3)
message_handler(void *user_data, const char *message, ...)
{
  char text[BUFFER_SIZE];
  va_list arguments;

  va_start(arguments, message);
  raptor_vsnprintf2(text, sizeof(text), message, arguments);
  va_end(arguments);
  add_message((result*)user_data, text);
}


/* Call the functions that decode escapes in an IRI and in a name */
static int
check_escapes(void)
{
  result r;
  char input[BUFFER_SIZE];
  char expected[BUFFER_SIZE];
  char message[BUFFER_SIZE];
  size_t i, j, len;
  int failures = 0;

  for(i = 0; i < sizeof(escape_cases) / sizeof(escape_cases[0]); i++) {
    for(j = 0; j < sizeof(chars) / sizeof(chars[0]); j++) {
      raptor_stringbuffer *sb = raptor_new_stringbuffer();

      if(!sb)
        return failures + 1;
      expected_message(message, escape_cases[i].message, &chars[j]);

      len = make_input(input, &escape_cases[i], &chars[j]);
      raptor_snprintf(expected, sizeof(expected), "Turtle URI error - %s",
                      message);
      memset(&r, 0, sizeof(r));
      raptor_stringbuffer_append_turtle_string(sb, (unsigned char*)input, len,
                                               '>', message_handler, &r, 1);
      failures += check_result(&r, "URI", input, expected);
      raptor_free_stringbuffer(sb);

      raptor_snprintf(expected, sizeof(expected), "Turtle name error - %s",
                      message);
      memset(&r, 0, sizeof(r));
      raptor_turtle_expand_qname_escapes((unsigned char*)input, len,
                                         message_handler, &r);
      failures += check_result(&r, "name", input, expected);
    }
  }
  return failures;
}
#endif
#endif /* any of the parsers */


int
main(int argc, char **argv)
{
  raptor_world *world;
  raptor_uri *base = NULL;
  int failures = 1;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    goto tidy;
  base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  if(!base)
    goto tidy;

  failures = 0;
#if defined(RAPTOR_PARSER_TURTLE) || defined(RAPTOR_PARSER_TRIG)
  failures += CHECK_SYNTAX("turtle", turtle_cases, 1);
  failures += CHECK_SYNTAX("trig", turtle_cases, 1);
  failures += check_escapes();
#endif
#if defined(RAPTOR_PARSER_NTRIPLES) || defined(RAPTOR_PARSER_NQUADS)
  /* These skip a bad line, so the parse itself does not fail */
  failures += CHECK_SYNTAX("ntriples", ntriples_cases, 0);
  failures += CHECK_SYNTAX("nquads", ntriples_cases, 0);
  failures += check_nul(world, base, "ntriples");
  failures += check_nul(world, base, "nquads");
#endif
#ifdef RAPTOR_PARSER_NQUADS
  failures += CHECK_SYNTAX("nquads", nquads_cases, 0);
#endif

  tidy:
  if(base)
    raptor_free_uri(base);
  if(world)
    raptor_free_world(world);
  return failures ? 1 : 0;
}
