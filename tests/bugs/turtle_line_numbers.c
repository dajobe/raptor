/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * turtle_line_numbers.c - Raptor test for the line numbers of Turtle errors
 *
 * Raptor 2.0.16 reported errors in Turtle and TriG one line early.
 *
 * Each input is parsed in one chunk, one byte at a time and split in two
 * at every byte, with the same parser, and must always give the first
 * error on the same line.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define PREFIX "@prefix : <http://example.org/> ."
#define TRIPLE ":a :b 1 ."

typedef struct {
  const char *name;
  /* line of the error */
  int line;
  const char *content;
} test_case;

/* Turtle that is also TriG */
static const test_case turtle_cases[] = {
  { "first line", 1, PREFIX " :a :b :c :d .\n" },
  { "first line with no newline", 1, "<a> <b> ! ." },
  { "second line", 2, PREFIX "\n:a :b :c :d .\n" },
  { "later line", 5,
    PREFIX "\n" TRIPLE "\n" TRIPLE "\n" TRIPLE "\n:a :b :c :d .\n" TRIPLE
    "\n" },
  { "unexpected character", 3, PREFIX "\n" TRIPLE "\n:a :b ! .\n" },
  { "string escape", 3, PREFIX "\n" TRIPLE "\n:a :b \"\\q\" .\n" },
  { "undeclared prefix", 3, PREFIX "\n" TRIPLE "\n:a :b x:c .\n" TRIPLE "\n" },
  { "blank lines and comments", 6,
    "# one\n\n" PREFIX " # three\n\n# five\n:a :b :c :d .\n" },
  { "inside a statement", 4, PREFIX "\n:a :b 1,\n  2,\n  ! .\n" },
  { "after a string with newlines", 5,
    PREFIX "\n:a :b \"\"\"x\n\ny\"\"\" .\n:a :b :c :d .\n" },
  { "after a string with newlines in single quotes", 4,
    PREFIX "\n:a :b '''x\ny''' .\n:a :b :c :d .\n" },
  { "CR LF", 4, PREFIX "\r\n" TRIPLE "\r\n# three\r\n:a :b :c :d .\r\n" },
  { "CR", 4, PREFIX "\r" TRIPLE "\r# three\r:a :b :c :d .\r" }
};

static const test_case trig_cases[] = {
  { "in a graph", 4, PREFIX "\n:g {\n" TRIPLE "\n:a :b :c :d .\n}\n" },
  { "after a graph", 5,
    PREFIX "\n:g {\n" TRIPLE "\n}\n:a :b :c :d .\n" }
};


static void
line_log_handler(void *user_data, raptor_log_message *message)
{
  int *line = (int*)user_data;

  if(message->level >= RAPTOR_LOG_LEVEL_ERROR && !*line)
    *line = message->locator ? raptor_locator_line(message->locator) : -1;
}


/* Parse with a first chunk of SPLIT bytes and then the rest, or one byte
 * at a time if SPLIT is more than LEN */
static void
parse(raptor_parser *parser, raptor_uri *base_uri, const char *content,
      size_t len, size_t split)
{
  const unsigned char *s = (const unsigned char*)content;
  int rc = raptor_parser_parse_start(parser, base_uri);

  if(split > len) {
    for(; !rc && len; s++, len--)
      rc = raptor_parser_parse_chunk(parser, s, 1, len == 1);
    return;
  }

  if(!rc && split)
    rc = raptor_parser_parse_chunk(parser, s, split, 0);
  if(!rc)
    (void)raptor_parser_parse_chunk(parser, s + split, len - split, 1);
}


static int
check_lines(raptor_world *world, raptor_uri *base_uri, const char *syntax,
            const test_case *tests, size_t count)
{
  raptor_parser *parser;
  size_t i;
  int line = 0;
  int failures = 0;

  /* a parser that is not built in is skipped */
  if(!raptor_world_is_parser_name(world, syntax))
    return 0;

  parser = raptor_new_parser(world, syntax);
  if(!parser) {
    fprintf(stderr, "failed to create %s parser\n", syntax);
    return 1;
  }
  raptor_world_set_log_handler(world, &line, line_log_handler);

  for(i = 0; i < count; i++) {
    size_t len = strlen(tests[i].content);
    size_t split;

    for(split = 0; split <= len + 1; split++) {
      line = 0;
      parse(parser, base_uri, tests[i].content, len, split);
      if(line != tests[i].line) {
        fprintf(stderr, "%s, %s, split at %u of %u: error on line %d "
                "was reported on line %d\n",
                syntax, tests[i].name, (unsigned int)split, (unsigned int)len,
                tests[i].line, line);
        failures++;
        break;
      }
    }
  }

  raptor_world_set_log_handler(world, NULL, NULL);
  raptor_free_parser(parser);
  return failures;
}


int
main(int argc, char **argv)
{
  raptor_world *world;
  raptor_uri *base_uri = NULL;
  int failures = 1;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    goto tidy;
  base_uri = raptor_new_uri(world,
                            (const unsigned char*)"http://example.org/doc");
  if(!base_uri)
    goto tidy;

  failures = check_lines(world, base_uri, "turtle", turtle_cases,
                         sizeof(turtle_cases) / sizeof(turtle_cases[0]));
  failures += check_lines(world, base_uri, "trig", turtle_cases,
                          sizeof(turtle_cases) / sizeof(turtle_cases[0]));
  failures += check_lines(world, base_uri, "trig", trig_cases,
                          sizeof(trig_cases) / sizeof(trig_cases[0]));

  tidy:
  if(base_uri)
    raptor_free_uri(base_uri);
  if(world)
    raptor_free_world(world);
  return failures ? 1 : 0;
}
