/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue151.c - Raptor test for GitHub issue 151
 * raptor_parser_parse_abort() from a handler does not stop the parser
 * within a chunk
 *
 * This covers the N-Triples and N-Quads parsers.  After an abort from any
 * handler or between chunks they must deliver no more statements, end the
 * graph that they started, and fail that chunk and every later one.  The
 * parser must then be able to parse another document, without anything
 * that it had not read of the aborted one.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

typedef enum {
  ABORT_NEVER,
  ABORT_STATEMENT,      /* from the handler of a statement */
  ABORT_GRAPH_START,    /* from the handler of the graph start mark */
  ABORT_GRAPH_END,      /* from the handler of the graph end mark */
  ABORT_LOG,            /* from the log handler, over a syntax error */
  ABORT_BETWEEN         /* between two chunks */
} abort_mode;

typedef struct {
  const char *label;
  abort_mode mode;
  int at;               /* ABORT_STATEMENT: the statement that aborts */
  int statements;       /* expected: statements delivered */
  int errors;           /* expected: errors logged */
} abort_test;

/* Each document has three statements, with a syntax error before the
 * last one */
static const abort_test abort_tests[] = {
  { "no abort", ABORT_NEVER, 0, 3, 1 },
  { "abort at statement 1", ABORT_STATEMENT, 1, 1, 0 },
  { "abort at statement 2", ABORT_STATEMENT, 2, 2, 0 },
  { "abort at statement 3", ABORT_STATEMENT, 3, 3, 1 },
  { "abort at graph start", ABORT_GRAPH_START, 0, 0, 0 },
  { "abort at graph end", ABORT_GRAPH_END, 0, 3, 1 },
  { "abort at error", ABORT_LOG, 0, 2, 1 },
  { "abort between chunks", ABORT_BETWEEN, 0, 1, 0 }
};

#define N_TESTS (sizeof(abort_tests) / sizeof(abort_tests[0]))

#define TRIPLE(o) "<http://example.org/s> <http://example.org/p> \"" o "\""

/* The first line of a document, and the rest of it */
static const struct {
  const char *syntax;
  const char *first;
  const char *rest;
} documents[] = {
  { "ntriples",
    TRIPLE("1") " .\n",
    TRIPLE("2") " .\n" TRIPLE("\\q") " .\n" TRIPLE("3") " .\n" },
  { "nquads",
    TRIPLE("1") " <http://example.org/g> .\n",
    TRIPLE("2") " .\n" TRIPLE("\\q") " .\n"
    TRIPLE("3") " <http://example.org/g> .\n" }
};

#define N_DOCUMENTS (sizeof(documents) / sizeof(documents[0]))

typedef struct {
  raptor_parser *parser;
  const abort_test *test;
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
  if(state->test->mode == ABORT_LOG)
    raptor_parser_parse_abort(state->parser);
}

static void
issue151_statement_handler(void *user_data, raptor_statement *statement)
{
  parse_state *state = (parse_state*)user_data;

  (void)statement;
  state->statements++;
  if(state->test->mode == ABORT_STATEMENT &&
     state->statements == state->test->at)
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
  if(state->test->mode == (is_start ? ABORT_GRAPH_START : ABORT_GRAPH_END))
    raptor_parser_parse_abort(state->parser);
}

static int
issue151_parse(raptor_parser *parser, const char *content, int is_end)
{
  return raptor_parser_parse_chunk(parser, (const unsigned char*)content,
                                   strlen(content), is_end);
}

/* Parse a document in one chunk, or in two split after its first line */
static int
issue151_run(raptor_world *world, raptor_uri *base_uri, size_t document,
             const abort_test *test, int chunks)
{
  const char *syntax = documents[document].syntax;
  parse_state state;
  char content[512];
  int rc;
  int late_rc;
  int statements;
  int failed = 0;

  memset(&state, 0, sizeof(state));
  state.test = test;
  state.parser = raptor_new_parser(world, syntax);
  if(!state.parser)
    return 1;

  raptor_world_set_log_handler(world, &state, issue151_log_handler);
  raptor_parser_set_statement_handler(state.parser, &state,
                                      issue151_statement_handler);
  raptor_parser_set_graph_mark_handler(state.parser, &state,
                                       issue151_graph_mark_handler);

  if(raptor_parser_parse_start(state.parser, base_uri))
    failed = 1;

  if(chunks == 1) {
    strcpy(content, documents[document].first);
    strcat(content, documents[document].rest);
    rc = issue151_parse(state.parser, content, 1);
  } else {
    rc = issue151_parse(state.parser, documents[document].first, 0);
    if(test->mode == ABORT_BETWEEN) {
      if(rc)
        failed = 1;
      raptor_parser_parse_abort(state.parser);
    }
    /* sent after a chunk that failed as well, which must stay failed */
    if(issue151_parse(state.parser, documents[document].rest, 1))
      rc = 1;
    else if(rc)
      failed = 1;
  }

  /* the end of the input again, after which nothing can be delivered */
  statements = state.statements;
  late_rc = raptor_parser_parse_chunk(state.parser, NULL, 0, 1);

  if(failed || !rc != (test->mode == ABORT_NEVER) || !late_rc != !rc ||
     state.statements != statements || statements != test->statements ||
     state.errors != test->errors || state.starts != 1 || state.ends != 1) {
    fprintf(stderr,
            "%s: %s, %d chunks: returned %d then %d with %d statements, "
            "%d errors, %d graph starts and %d ends, "
            "expected %d statements, %d errors, 1 start and 1 end\n",
            syntax, test->label, chunks, rc, late_rc, state.statements,
            state.errors, state.starts, state.ends, test->statements,
            test->errors);
    failed = 1;
  }

  /* Another document in the same parser gets only its own statement */
  state.test = &abort_tests[0];
  state.statements = state.starts = state.ends = state.errors = 0;
  if(raptor_parser_parse_start(state.parser, base_uri) ||
     issue151_parse(state.parser, documents[document].first, 1) ||
     state.statements != 1 || state.errors || state.starts != 1 ||
     state.ends != 1) {
    fprintf(stderr,
            "%s: %s, %d chunks: the next document gave %d statements, "
            "%d errors, %d graph starts and %d ends, "
            "expected 1, 0, 1 and 1\n",
            syntax, test->label, chunks, state.statements, state.errors,
            state.starts, state.ends);
    failed = 1;
  }

  raptor_free_parser(state.parser);
  raptor_world_set_log_handler(world, NULL, NULL);

  return failed;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  raptor_uri *base_uri;
  size_t document;
  size_t i;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;
  base_uri = raptor_new_uri(world,
                            (const unsigned char*)"http://example.org/doc");
  if(!base_uri) {
    raptor_free_world(world);
    return 1;
  }

  for(document = 0; document < N_DOCUMENTS; document++) {
    for(i = 0; i < N_TESTS; i++) {
      int chunks;

      for(chunks = 1; chunks <= 2; chunks++) {
        if(abort_tests[i].mode == ABORT_BETWEEN && chunks == 1)
          continue;
        failures += issue151_run(world, base_uri, document, &abort_tests[i],
                                 chunks);
      }
    }
  }

  raptor_free_uri(base_uri);
  raptor_free_world(world);

  return failures ? 1 : 0;
}
