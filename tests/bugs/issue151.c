/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue151.c - Raptor test for GitHub issue 151
 * raptor_parser_parse_abort() from a handler does not stop the parser
 * within a chunk
 *
 * This covers the N-Triples, N-Quads, RDF/JSON and RSS parsers, each one
 * used directly and chosen by the guess parser.  After an abort from any
 * handler or between chunks they must deliver no more statements, log no
 * more errors, end the graph that they started, and fail that chunk and
 * every later one.  The parser must then be able to parse another
 * document, without anything that it had not read of the aborted one.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

typedef enum {
  ABORT_NEVER,
  ABORT_BEFORE,         /* before the first chunk */
  ABORT_STATEMENT,      /* from the handler of a statement */
  ABORT_NAMESPACE,      /* from the handler of a namespace */
  ABORT_GRAPH_START,    /* from the handler of the graph start mark */
  ABORT_GRAPH_END,      /* from the handler of the graph end mark */
  ABORT_LOG,            /* from the log handler, over an error */
  ABORT_BETWEEN         /* between two chunks */
} abort_mode;

static const char* const mode_labels[] = {
  "no abort",
  "abort before the first chunk",
  "abort at statement",
  "abort at namespace",
  "abort at graph start",
  "abort at graph end",
  "abort at error",
  "abort between chunks"
};

#define N_MODES (sizeof(mode_labels) / sizeof(mode_labels[0]))

#define HAS_MARKS      1        /* delivers graph marks */
#define HAS_NAMESPACES 2        /* delivers namespaces */
#define ONE_END        4        /* repeats itself if its end is sent twice */

typedef struct {
  const char *syntax;
  const char *base_uri;         /* one that guess recognises */
  int flags;
  int statements;
  int first_statements;         /* number delivered by the first part */
  int errors;                   /* 1 if there is an error, which does not
                                 * stop the parser, just before the last
                                 * statement */
  const char *first;            /* the document is in two parts */
  const char *rest;
} test_document;

#define TRIPLE(o) "<http://example.org/s> <http://example.org/p> \"" o "\""

#define JSON_TERM(name, type, value) \
  "\"" name "\":{" type "\"value\":\"" value "\"}"
#define JSON_URI "\"type\":\"uri\","
#define JSON_LITERAL "\"type\":\"literal\","
/* An unknown type is an error, but another type can replace it */
#define JSON_BAD_LITERAL "\"type\":\"bad\"," JSON_LITERAL
#define JSON_TRIPLE(type, o) \
  "{" JSON_TERM("subject", JSON_URI, "http://example.org/s") "," \
  JSON_TERM("predicate", JSON_URI, "http://example.org/p") "," \
  JSON_TERM("object", type, o) "}"

static const test_document documents[] = {
  { "ntriples", "http://example.org/doc.nt", HAS_MARKS, 3, 1, 1,
    TRIPLE("1") " .\n",
    TRIPLE("2") " .\n" TRIPLE("\\q") " .\n" TRIPLE("3") " .\n" },
  { "nquads", "http://example.org/doc.nq", HAS_MARKS, 3, 1, 1,
    TRIPLE("1") " <http://example.org/g> .\n",
    TRIPLE("2") " .\n" TRIPLE("\\q") " .\n"
    TRIPLE("3") " <http://example.org/g> .\n" },
  /* triples */
  { "json", "http://example.org/triples.json", 0, 3, 1, 1,
    "{\"triples\":[" JSON_TRIPLE(JSON_LITERAL, "1"),
    "," JSON_TRIPLE(JSON_LITERAL, "2") ","
    JSON_TRIPLE(JSON_BAD_LITERAL, "3") "]}" },
  /* resources */
  { "json", "http://example.org/resources.json", 0, 3, 1, 1,
    "{\"http://example.org/s\":{\"http://example.org/p\":["
    "{" JSON_LITERAL "\"value\":\"1\"}",
    ",{" JSON_LITERAL "\"value\":\"2\"},"
    "{" JSON_BAD_LITERAL "\"value\":\"3\"}]}}" },
  /* These use each of the places that make statements: types, fields,
   * the resource and string attributes of blocks, and connections from
   * the channel and from the sequence of items.  There are none until
   * the end of the document. */
  { "rss-tag-soup", "http://example.org/feed.rss",
    HAS_MARKS | HAS_NAMESPACES | ONE_END, 22, 0, 0,
    "<rss version=\"2.0\"><channel><title>Channel</title>"
    "<link>http://example.org/</link>"
    "<image><title>Image</title><url>http://example.org/i.png</url></image>",
    "<item><title>Item 1</title><link>http://example.org/1</link>"
    "<enclosure url=\"http://example.org/1.mp3\" length=\"10\""
    " type=\"audio/mpeg\"/></item>"
    "<item><title>Item 2</title><link>http://example.org/2</link></item>"
    "</channel></rss>" },
  { "rss-tag-soup", "http://example.org/feed.atom",
    HAS_MARKS | HAS_NAMESPACES | ONE_END, 16, 0, 0,
    "<feed xmlns=\"http://www.w3.org/2005/Atom\"><title>Feed</title>"
    "<id>http://example.org/</id>",
    "<entry><title>Entry</title><id>http://example.org/1</id>"
    "<link rel=\"self\" href=\"http://example.org/1\"/></entry></feed>" }
};

#define N_DOCUMENTS (sizeof(documents) / sizeof(documents[0]))

typedef struct {
  raptor_parser *parser;
  abort_mode mode;
  int at;               /* ABORT_STATEMENT: the statement that aborts */
  int statements;
  int starts;
  int ends;
  int errors;
} parse_state;

static void
issue151_log_handler(void *user_data, raptor_log_message *message)
{
  parse_state *state = (parse_state*)user_data;

  if(message->level < RAPTOR_LOG_LEVEL_ERROR)
    return;
  state->errors++;
  if(state->mode == ABORT_LOG)
    raptor_parser_parse_abort(state->parser);
}

static void
issue151_statement_handler(void *user_data, raptor_statement *statement)
{
  parse_state *state = (parse_state*)user_data;

  (void)statement;
  state->statements++;
  if(state->mode == ABORT_STATEMENT && state->statements == state->at)
    raptor_parser_parse_abort(state->parser);
}

static void
issue151_namespace_handler(void *user_data, raptor_namespace *nspace)
{
  parse_state *state = (parse_state*)user_data;

  (void)nspace;
  if(state->mode == ABORT_NAMESPACE)
    raptor_parser_parse_abort(state->parser);
}

static void
issue151_graph_mark_handler(void *user_data, raptor_uri *graph, int flags)
{
  parse_state *state = (parse_state*)user_data;
  int is_start = flags & RAPTOR_GRAPH_MARK_START;

  (void)graph;
  if(is_start)
    state->starts++;
  else
    state->ends++;
  if(state->mode == (is_start ? ABORT_GRAPH_START : ABORT_GRAPH_END))
    raptor_parser_parse_abort(state->parser);
}

static int
issue151_parse(raptor_parser *parser, const char *content, int is_end)
{
  return raptor_parser_parse_chunk(parser, (const unsigned char*)content,
                                   strlen(content), is_end);
}

/* Check the counts of a parse and start them again */
static int
issue151_check(parse_state *state, const char *label,
               int statements, int errors, int marks)
{
  int failed = state->statements != statements || state->errors != errors ||
               state->starts != marks || state->ends != marks;

  if(failed)
    fprintf(stderr,
            "%s: %d statements, %d errors, %d graph starts and %d ends, "
            "expected %d, %d, %d and %d\n",
            label, state->statements, state->errors, state->starts,
            state->ends, statements, errors, marks, marks);
  state->statements = state->errors = state->starts = state->ends = 0;
  return failed;
}

/* Parse a document in one chunk, or in two split between its parts */
static int
issue151_run(raptor_world *world, const test_document *document, int guess,
             abort_mode mode, int at, int chunks)
{
  /* guess does not pass on the handler of graph marks */
  int marks = !guess && (document->flags & HAS_MARKS);
  int statements = document->statements;
  int errors = document->errors;
  int expected_marks = marks;
  raptor_uri *base_uri;
  parse_state state;
  char label[128];
  char content[1024];
  int rc = 0;
  int failed = 0;

  switch(mode) {
    case ABORT_NEVER:
      break;
    case ABORT_BEFORE:
      statements = errors = expected_marks = 0;
      break;
    case ABORT_STATEMENT:
      if(at < statements)
        errors = 0;
      statements = at;
      break;
    case ABORT_NAMESPACE:
      if(!(document->flags & HAS_NAMESPACES))
        return 0;
      statements = errors = expected_marks = 0;
      break;
    case ABORT_GRAPH_START:
      if(!marks)
        return 0;
      statements = errors = 0;
      break;
    case ABORT_GRAPH_END:
      if(!marks)
        return 0;
      break;
    case ABORT_LOG:
      if(!errors)
        return 0;
      statements--;
      break;
    case ABORT_BETWEEN:
      if(chunks == 1)
        return 0;
      statements = document->first_statements;
      errors = 0;
      if(!statements)
        expected_marks = 0;
      break;
  }

  snprintf(label, sizeof(label), "%s%s: %s %d, %d chunks",
           guess ? "guess " : "", document->base_uri, mode_labels[mode], at,
           chunks);

  memset(&state, 0, sizeof(state));
  state.mode = mode;
  state.at = at;
  base_uri = raptor_new_uri(world, (const unsigned char*)document->base_uri);
  state.parser = raptor_new_parser(world, guess ? "guess" : document->syntax);
  if(!base_uri || !state.parser) {
    if(base_uri)
      raptor_free_uri(base_uri);
    if(state.parser)
      raptor_free_parser(state.parser);
    return 1;
  }

  raptor_world_set_log_handler(world, &state, issue151_log_handler);
  raptor_parser_set_statement_handler(state.parser, &state,
                                      issue151_statement_handler);
  raptor_parser_set_namespace_handler(state.parser, &state,
                                      issue151_namespace_handler);
  raptor_parser_set_graph_mark_handler(state.parser, &state,
                                       issue151_graph_mark_handler);

  if(raptor_parser_parse_start(state.parser, base_uri))
    failed = 1;
  if(mode == ABORT_BEFORE)
    raptor_parser_parse_abort(state.parser);

  strcpy(content, document->first);
  strcat(content, document->rest);
  if(chunks == 1)
    rc = issue151_parse(state.parser, content, 1);
  else {
    rc = issue151_parse(state.parser, document->first, 0);
    if(mode == ABORT_BETWEEN) {
      if(rc)
        failed = 1;
      raptor_parser_parse_abort(state.parser);
    }
    /* sent after a chunk that failed as well, which must stay failed */
    if(issue151_parse(state.parser, document->rest, 1))
      rc = 1;
    else if(rc)
      failed = 1;
  }
  if(!rc != (mode == ABORT_NEVER))
    failed = 1;

  /* the end of the input again, after which nothing can be delivered */
  if(mode != ABORT_NEVER || !(document->flags & ONE_END)) {
    if(!raptor_parser_parse_chunk(state.parser, NULL, 0, 1) != !rc)
      failed = 1;
  }
  if(failed)
    fprintf(stderr, "%s: a call returned the wrong status, chunk gave %d\n",
            label, rc);

  if(guess && mode != ABORT_BEFORE &&
     strcmp(raptor_parser_get_name(state.parser), document->syntax)) {
    fprintf(stderr, "%s: guessed %s\n", label,
            raptor_parser_get_name(state.parser));
    failed = 1;
  }

  if(issue151_check(&state, label, statements, errors, expected_marks))
    failed = 1;

  /* The same parser then reads the whole of another document */
  state.mode = ABORT_NEVER;
  strcat(label, ", next document");
  if(raptor_parser_parse_start(state.parser, base_uri) ||
     issue151_parse(state.parser, content, 1)) {
    fprintf(stderr, "%s: failed\n", label);
    failed = 1;
  }
  if(issue151_check(&state, label, document->statements, document->errors,
                    marks))
    failed = 1;

  raptor_free_parser(state.parser);
  raptor_free_uri(base_uri);
  raptor_world_set_log_handler(world, NULL, NULL);

  return failed;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  size_t i;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;

  for(i = 0; i < N_DOCUMENTS; i++) {
    const test_document *document = &documents[i];
    int guess;

    /* Not every parser is in every build */
    if(!raptor_world_is_parser_name(world, document->syntax))
      continue;

    for(guess = 0; guess <= 1; guess++) {
      int mode;

      if(guess && !raptor_world_is_parser_name(world, "guess"))
        continue;

      for(mode = 0; mode < (int)N_MODES; mode++) {
        int last = (mode == ABORT_STATEMENT) ? document->statements : 1;
        int at;

        for(at = 1; at <= last; at++) {
          failures += issue151_run(world, document, guess, (abort_mode)mode,
                                   at, 1);
          failures += issue151_run(world, document, guess, (abort_mode)mode,
                                   at, 2);
        }
      }
    }
  }

  raptor_free_world(world);

  return failures ? 1 : 0;
}
