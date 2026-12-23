/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * turtle.c - Fault injection tests of the Turtle parser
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

/* These tests need the Turtle parser.  A build without it has the
 * empty table at the end of this file. */
#ifdef RAPTOR_PARSER_TURTLE


/* The prefixes of one document are not declared in the next.  A parser
 * that is started again must reject a name that only the document
 * before it declared, and deliver nothing for it. */
static int
test_reuse(raptor_world* world)
{
  const unsigned char first[] =
    "@prefix ex: <http://example.org/ns#> .\nex:s ex:p 1 .";
  const unsigned char second[] = "ex:s ex:p 2 .";
  int count = 0;
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    injected = logs = 0;
    failed = raptor_parser_parse_chunk(parser, first, sizeof(first) - 1, 1) ||
             count != 1 || logs;
    if(!failed) {
      count = 0;
      failed = raptor_parser_parse_start(parser, base);
      if(!failed) {
        raptor_parser_parse_chunk(parser, second, sizeof(second) - 1, 1);
        failed = !logs || count;
      }
    }
  }
  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  return failed;
}


#define INTEGER_TOKEN "123456789012345678901234567890123456"

/* A token copy that fails is not an error in the input and is not the end
 * of it either.  The long integer gives the lexer a distinctive allocation
 * size.  Fail once between triples and once with a subject and predicate
 * still on the grammar stack, then reuse the parser and check for exactly
 * one triple. */
static int
test_token(raptor_world* world)
{
  const unsigned char doc[] = "<s> <p> 1 . " INTEGER_TOKEN " .";
  const unsigned char partial[] = "<s> <p> " INTEGER_TOKEN " .";
  const unsigned char valid[] = "<s> <p> 1 .";
  int count = 0;
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    int rc;
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    injected = logs = 0;
    /* Target the numeric token copy, including its terminating NUL. */
    armed.token_size = sizeof(INTEGER_TOKEN);
    rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
    armed.token_size = 0;
    failed = !injected || !rc || logs || count != 1;
    if(!failed && !raptor_parser_parse_start(parser, base)) {
      /* Leave a subject and predicate on the push parser stack. */
      injected = 0;
      armed.token_size = sizeof(INTEGER_TOKEN);
      rc = raptor_parser_parse_chunk(parser, partial, sizeof(partial) - 1, 1);
      armed.token_size = 0;
      failed = !injected || !rc || logs || count != 1;
    } else
      failed = 1;
    if(!failed) {
      count = logs = 0;
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, valid, sizeof(valid) - 1, 1) ||
               count != 1 || logs;
    }
  }
  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  return failed;
}


/* A genuine undeclared prefix on line 2 is still an error in the input,
 * reported once with its place and counted by the parser as one error,
 * and the parser can be used again after it. */
static int
test_prefix(raptor_world* world)
{
  const unsigned char bad[] = "\nundeclared:s <p> 1 .";
  const unsigned char valid[] = "<s> <p> 1 .";
  int count = 0;
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    located = injected = logs = 0;
    failed = !raptor_parser_parse_chunk(parser, bad, sizeof(bad) - 1, 1) ||
             logs != 1 || !located ||
             raptor_parser_get_error_count(parser) != 1;
    if(!failed) {
      count = logs = 0;
      failed = raptor_parser_parse_start(parser, base) ||
               raptor_parser_parse_chunk(parser, valid, sizeof(valid) - 1, 1) ||
               count != 1 || logs;
    }
  }
  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  return failed;
}


/* Stop the parse from the log handler, as an application may do over
 * any diagnostic */
static void
abort_on_log(void* data, raptor_log_message* message)
{
  raptor_parser_parse_abort((raptor_parser*)data);
  count_logs(NULL, message);
}

/* An escape for a character that a URI cannot hold is a fault in the
 * input that fails the token, so no statement is made from the part of
 * the URI before it.  In mode 1 the log handler stops the parse over the
 * diagnostic: nothing the scanner made of the token by then may be left
 * behind, which Valgrind checks. */
static int
test_uri_escape(raptor_world* world)
{
  const unsigned char doc[] = "<http://example.org/a\\u0020b> <p> <o> .";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = !base;
  int mode;

  for(mode = 0; mode < 2 && !failed; mode++) {
    int count = 0;
    raptor_parser* parser = raptor_new_parser(world, "turtle");

    if(!parser || raptor_parser_parse_start(parser, base))
      failed = 1;
    else {
      raptor_parser_set_statement_handler(parser, &count, count_statement);
      if(mode)
        raptor_world_set_log_handler(world, parser, abort_on_log);
      logs = injected = 0;
      failed = !raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
               logs != 1 || count;
      raptor_world_set_log_handler(world, NULL, count_logs);
    }
    if(failed)
      fprintf(stderr, "URI escape mode %d failed (logs %d, statements %d)\n",
              mode, logs, count);
    if(parser)
      raptor_free_parser(parser);
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* A blank node label of a length that no other allocation of these
 * documents has, for the copy that the scanner makes of it */
#define LABEL_TOKEN "b23456789012345678901234567890123456789012345678901234567"

/* The scanner hands the grammar a token that owns what it allocated.  A
 * parse that is aborted while the scanner makes one, here at the copy of
 * a blank node label, still gets the token back from the scanner but
 * does not give it to the grammar, so it has to release it: Valgrind
 * checks that.  No statement is made and nothing is wrong with the
 * input. */
static int
test_abort_token(raptor_world* world)
{
  const unsigned char doc[] = "<s> <p> _:" LABEL_TOKEN " .";
  int count = 0;
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    int rc;
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    injected = logs = 0;
    armed.token_size = sizeof(LABEL_TOKEN);
    armed.abort_parser = parser;
    rc = raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
    armed.token_size = 0;
    armed.abort_parser = NULL;
    failed = !injected || !rc || logs || count;
  }
  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  return failed;
}


/* The graph marks and statements of a TriG parse, which a parser gives
 * to both of its handlers */
struct trig_marks {
  int statements;
  int starts;
  int ends;
  int named;      /* End marks that name the graph */
};

static void
count_trig_marks(void* data, raptor_uri* graph, int flags)
{
  struct trig_marks* marks = (struct trig_marks*)data;
  if(flags & RAPTOR_GRAPH_MARK_START)
    marks->starts++;
  else {
    marks->ends++;
    if(graph && !strcmp((const char*)raptor_uri_as_string(graph), "urn:g"))
      marks->named++;
  }
}

static void
count_trig_statement(void* data, raptor_statement* statement)
{
  ((struct trig_marks*)data)->statements++;
}

/* A graph that a TriG document declares gets a start mark at its opening
 * brace and an end mark at its closing one.  A parse that fails inside
 * the graph, over a token or over the syntax, never reaches the closing
 * brace and must end the graph in the chunk that fails, naming it.  A
 * graph that is still open when its parser is destroyed gets no mark
 * then: nothing is delivered outside a parse. */
static int
test_graph_marks(raptor_world* world)
{
  static const char* const docs[4][2] = {
    /* a token that fails, in a later chunk than the opening brace */
    { "<urn:g> { <s> <p> <o> .\n", "<s> <p> <http://example.org/a\\u0020b> . }" },
    /* a syntax error */
    { "<urn:g> { <s> <p> . }", NULL },
    /* the default graph in braces */
    { "{ <s> <p> <o> .\n", "<s> <p> <http://example.org/a\\u0020b> . }" },
    /* nothing wrong */
    { "<urn:g> { <s> <p> <o> . }", NULL }
  };
  struct trig_marks marks = { 0, 0, 0, 0 };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser;
  int failed = !base;
  int i;

  if(!raptor_world_is_parser_name(world, "trig")) {
    if(base)
      raptor_free_uri(base);
    return 0;
  }
  parser = raptor_new_parser(world, "trig");
  if(!parser)
    failed = 1;
  else {
    raptor_parser_set_statement_handler(parser, &marks, count_trig_statement);
    raptor_parser_set_graph_mark_handler(parser, &marks, count_trig_marks);
  }
  for(i = 0; i < 4 && !failed; i++) {
    const char* first = docs[i][0];
    const char* second = docs[i][1];
    int good = (i == 3);
    int named = (i != 2);
    int rc = 0;

    marks.statements = marks.starts = marks.ends = marks.named = 0;
    logs = injected = 0;
    if(raptor_parser_parse_start(parser, base))
      failed = 1;
    else if(second) {
      failed = raptor_parser_parse_chunk(parser, (const unsigned char*)first,
                                         strlen(first), 0) ||
               marks.starts != 1 || marks.ends;
      rc = raptor_parser_parse_chunk(parser, (const unsigned char*)second,
                                     strlen(second), 1);
    } else
      rc = raptor_parser_parse_chunk(parser, (const unsigned char*)first,
                                     strlen(first), 1);
    if(!failed)
      failed = (!rc) != good || (!logs) != good || marks.starts != 1 ||
               marks.ends != 1 || marks.named != named;
    if(!failed) {
      /* The parser names no graph once it has ended the one it was in */
      raptor_uri* current = raptor_parser_get_graph(parser);
      if(current) {
        raptor_free_uri(current);
        failed = 1;
      }
    }
    if(failed)
      fprintf(stderr, "TriG graph marks of document %d: rc %d, logs %d, "
              "%d starts, %d ends, %d named\n", i, rc, logs, marks.starts,
              marks.ends, marks.named);
  }
  if(!failed) {
    /* A syntax error that the grammar recovers from, before a graph that
     * the same chunk opens and leaves open.  The chunk fails, so it ends
     * the graph, and the parse ends with it: the next chunk delivers
     * nothing. */
    static const char recovered[] = "<s> <p> .\n<urn:g> { <s> <p> <o> .\n";
    static const char rest[] = "<s> <p> <o2> . }\n<s> <p> <o3> .\n";
    int rc = 0;
    int later = 0;
    int statements = 0;

    marks.statements = marks.starts = marks.ends = marks.named = 0;
    logs = 0;
    failed = raptor_parser_parse_start(parser, base);
    if(!failed) {
      rc = raptor_parser_parse_chunk(parser, (const unsigned char*)recovered,
                                     sizeof(recovered) - 1, 0);
      failed = !rc || !logs || marks.starts != 1 || marks.ends != 1 ||
               marks.named != 1 || marks.statements != 1;
      if(!failed) {
        raptor_uri* current = raptor_parser_get_graph(parser);
        if(current) {
          raptor_free_uri(current);
          failed = 1;
        }
      }
      statements = marks.statements;
      later = raptor_parser_parse_chunk(parser, (const unsigned char*)rest,
                                        sizeof(rest) - 1, 1);
      if(!later || marks.starts != 1 || marks.ends != 1 ||
         marks.statements != statements)
        failed = 1;
    }
    if(failed)
      fprintf(stderr, "TriG graph marks after a recovered error: rc %d then "
              "%d, logs %d, %d starts, %d ends, %d named, %d statements\n",
              rc, later, logs, marks.starts, marks.ends, marks.named,
              marks.statements);
  }
  if(!failed) {
    /* An application can abort a parse between two chunks.  No chunk has
     * failed then, so the graph is still open, and the next chunk, which
     * fails without reading its input, ends it. */
    raptor_uri* current = NULL;
    int rc = 0;

    marks.statements = marks.starts = marks.ends = marks.named = 0;
    logs = 0;
    failed = raptor_parser_parse_start(parser, base) ||
             raptor_parser_parse_chunk(parser, (const unsigned char*)docs[0][0],
                                       strlen(docs[0][0]), 0) ||
             marks.starts != 1 || marks.ends;
    if(!failed) {
      raptor_parser_parse_abort(parser);
      rc = raptor_parser_parse_chunk(parser, (const unsigned char*)" }", 2, 1);
      current = raptor_parser_get_graph(parser);
      failed = !rc || marks.starts != 1 || marks.ends != 1 ||
               marks.named != 1 || marks.statements != 1 || current || logs;
      if(current)
        raptor_free_uri(current);
    }
    if(failed)
      fprintf(stderr, "TriG graph marks after an abort between chunks: rc %d, "
              "logs %d, %d starts, %d ends, %d named, %d statements\n", rc,
              logs, marks.starts, marks.ends, marks.named, marks.statements);
  }
  if(!failed) {
    marks.statements = marks.starts = marks.ends = marks.named = 0;
    logs = 0;
    failed = raptor_parser_parse_start(parser, base) ||
             raptor_parser_parse_chunk(parser, (const unsigned char*)docs[0][0],
                                       strlen(docs[0][0]), 0) ||
             marks.starts != 1 || marks.ends || logs;
  }
  if(parser)
    raptor_free_parser(parser);
  if(!failed && marks.ends) {
    fprintf(stderr, "A TriG graph mark was delivered by a destroyed parser\n");
    failed = 1;
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* A literal with both a language and a datatype is an error that a
 * grammar action reports for itself.  The grammar recovers from it, so a
 * valid statement after it in the same chunk is still delivered, but the
 * chunk fails and the parse ends with it like after any syntax error:
 * the next chunk delivers nothing. */
static int
test_recovery(raptor_world* world)
{
  /* The datatype is a URI in one rule and a prefixed name in the other */
  static const char* const first[2] = {
    "<s> <p> \"x\"@en^^<t> .\n<s> <p> <o> .\n",
    "@prefix ex: <http://example.org/ns#> .\n"
    "<s> <p> \"x\"@en^^ex:t .\n<s> <p> <o> .\n"
  };
  static const char second[] = "<s> <p> <o2> .\n";
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  int count = 0;
  int rc = 0;
  int later = 0;
  int failed = !parser || !base;
  int i;

  for(i = 0; i < 2 && !failed; i++) {
    count = 0;
    logs = injected = 0;
    if(raptor_parser_parse_start(parser, base)) {
      failed = 1;
      break;
    }
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    rc = raptor_parser_parse_chunk(parser, (const unsigned char*)first[i],
                                   strlen(first[i]), 0);
    failed = !rc || logs != 1 || count != 1 ||
             raptor_parser_get_error_count(parser) != 1;
    later = raptor_parser_parse_chunk(parser, (const unsigned char*)second,
                                      sizeof(second) - 1, 1);
    if(!later || logs != 1 || count != 1)
      failed = 1;
    if(failed)
      break;
  }
  if(failed)
    fprintf(stderr, "Turtle error recovery %d: rc %d then %d, logs %d, "
            "%d statements\n", i, rc, later, logs, count);
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Force the streaming input buffer to grow on a non-final chunk.  The
 * empty final chunk must still report the failed resize. */
static int
test_streaming(raptor_world* world)
{
  static unsigned char chunk[128 * 1024];
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    int rc;
    memset(chunk, ' ', sizeof(chunk));
    logs = injected = 0;
    armed.resize = 1;
    rc = raptor_parser_parse_chunk(parser, chunk, sizeof(chunk), 0);
    armed.resize = 0;
    failed = !injected || !rc || !raptor_parser_parse_chunk(parser, NULL, 0, 1) || logs;
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Reserve stream space with short complete tokens. The next chunk fits
 * in that space, but its single whitespace match must grow Flex's buffer. */
static int
test_long_token_resize(raptor_world* world)
{
  static const char triple[] = "<urn:s> <urn:p> <urn:o> .\n";
  static unsigned char chunk[128 * 1024];
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  size_t offset = 0;
  int failed = 1;

  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    /* Short comments pad the input without growing Flex's token buffer.
     * Finish with a triple so libfsp can discard the committed input. */
    while(offset + sizeof(triple) < sizeof(chunk)) {
      chunk[offset++] = '#';
      chunk[offset++] = '\n';
    }
    memcpy(chunk + offset, triple, sizeof(triple) - 1);
    if(!raptor_parser_parse_chunk(parser, chunk, offset + sizeof(triple) - 1, 0)) {
      int rc;
      memset(chunk, ' ', sizeof(chunk) / 2);
      injected = 0;
      armed.resize = 1;
      rc = raptor_parser_parse_chunk(parser, chunk, sizeof(chunk) / 2, 0);
      armed.resize = 0;
      failed = !injected || !rc || !raptor_parser_parse_chunk(parser, NULL, 0, 1);
    }
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Count the errors like count_logs() and note the ones about the length
 * of a language tag */
static void
count_language_logs(void* data, raptor_log_message* message)
{
  int* language = (int*)data;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR && message->text &&
     strstr(message->text, "Language tag exceeds"))
    (*language)++;
  count_logs(NULL, message);
}

/* A term cannot hold a language tag of more than 255 bytes.  That is an
 * error in the input and not a failed allocation: it is reported as what
 * it is and fails the parse, and the grammar recovers from it like from
 * a syntax error, so the statement after it is delivered. */
static int
test_long_language(raptor_world* world)
{
  enum { tag = 256 };
  static const char head[] = "<s> <p> \"x\"@";
  static const char tail[] = " .\n<s> <p> <o> .\n";
  char doc[sizeof(head) + tag + sizeof(tail)];
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  int language = 0;
  int count = 0;
  int rc = 0;
  int failed = 1;

  strcpy(doc, head);
  memset(doc + sizeof(head) - 1, 'a', tag);
  strcpy(doc + sizeof(head) - 1 + tag, tail);
  logs = injected = 0;
  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_parser_set_statement_handler(parser, &count, count_statement);
    raptor_world_set_log_handler(world, &language, count_language_logs);
    rc = raptor_parser_parse_chunk(parser, (const unsigned char*)doc,
                                   strlen(doc), 1);
    raptor_world_set_log_handler(world, NULL, count_logs);
    failed = !rc || logs != 1 || language != 1 || count != 1 || injected;
  }
  if(failed)
    fprintf(stderr, "Turtle long language tag: rc %d, logs %d of which %d "
            "about the tag, %d statements\n", rc, logs, language, count);
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Open @depth nested collections in a chunk of their own and fail each
 * allocation of that chunk in turn, counting the failures in @count.
 * Only the opening parentheses are swept, so that the list nodes made
 * later are not.  Returns non-zero if a pass went wrong. */
static int
sweep_nesting(raptor_parser* parser, raptor_uri* base, int depth, int* count)
{
  enum { limit = 256 };
  unsigned char opening[limit + 1];
  unsigned char closing[limit + 3];
  const unsigned char start[] = "<s> <p> ";
  int index;

  if(depth > limit)
    return 1;
  memset(opening, '(', depth);
  opening[depth] = ' ';
  closing[0] = '1';
  memset(closing + 1, ')', depth);
  memcpy(closing + depth + 1, " .", 2);
  *count = 0;
  for(index = 1; ; index++) {
    int rc;
    logs = injected = 0;
    if(raptor_parser_parse_start(parser, base) ||
       raptor_parser_parse_chunk(parser, start, sizeof(start) - 1, 0))
      return 1;
    remaining = index;
    rc = raptor_parser_parse_chunk(parser, opening, depth + 1, 0);
    remaining = 0;
    if(logs || !!rc != injected)
      return 1;
    if(!injected)
      return raptor_parser_parse_chunk(parser, closing, depth + 3, 1) || logs;
    (*count)++;
    if(!raptor_parser_parse_chunk(parser, NULL, 0, 1) || logs)
      return 1;
  }
}

/* Force Bison to grow its initial 200-entry stack and fail to.  Nesting
 * that fits the initial stack shows how many allocations the chunk has
 * without the growth: the deep one must have more, or this test did not
 * reach the stack and its depths need to change with the parser's. */
static int
test_stack(raptor_world* world)
{
  enum { shallow = 100, deep = 215 };
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  int fits = 0;
  int grows = 0;
  int failed = 1;

  if(parser && base) {
    failed = sweep_nesting(parser, base, shallow, &fits) ||
             sweep_nesting(parser, base, deep, &grows);
    if(!failed && grows <= fits) {
      fprintf(stderr, "Nesting %d deep had %d allocations and %d deep had %d\n",
              shallow, fits, deep, grows);
      failed = 1;
    }
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Count the errors like count_logs() and note the ones about nesting */
static void
count_nesting_logs(void* data, raptor_log_message* message)
{
  int* nesting = (int*)data;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR && message->text &&
     strstr(message->text, "nested too deeply"))
    (*nesting)++;
  count_logs(NULL, message);
}

/* Bison reports its stack limit and a failed stack allocation with the
 * same message.  Only the limit is a fault in the input, so it alone
 * must be diagnosed, and as what it is; test_stack() covers the silent
 * case.  The collections are closed again and the statement is ended,
 * so the input has no other fault to report. */
static int
test_depth(raptor_world* world)
{
  enum { depth = 10100 };
  static unsigned char doc[8 + 2 * depth + 2];
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  int nesting = 0;
  int failed = 1;

  memcpy(doc, "<s> <p> ", 8);
  memset(doc + 8, 0x28, depth);
  memset(doc + 8 + depth, 0x29, depth);
  memcpy(doc + 8 + 2 * depth, " .", 2);
  if(parser && base && !raptor_parser_parse_start(parser, base)) {
    raptor_world_set_log_handler(world, &nesting, count_nesting_logs);
    logs = injected = 0;
    failed = !raptor_parser_parse_chunk(parser, doc, sizeof(doc), 1) ||
             logs != 1 || nesting != 1 || injected;
    raptor_world_set_log_handler(world, NULL, count_logs);
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


static int
test_sweep(raptor_world* world)
{
  return sweep_parser(world, "turtle", turtle_doc, NULL);
}


const fault_test tests_turtle[] = {
  { "reuse", test_reuse },
  { "token", test_token },
  { "prefix", test_prefix },
  { "uri-escape", test_uri_escape },
  { "abort-token", test_abort_token },
  { "graph-marks", test_graph_marks },
  { "recovery", test_recovery },
  { "streaming", test_streaming },
  { "long-token-resize", test_long_token_resize },
  { "long-language", test_long_language },
  { "stack", test_stack },
  { "depth", test_depth },
  { "sweep", test_sweep },
  TEST_END
};

#else

/* A build without the Turtle parser has none of these tests */
const fault_test tests_turtle[] = { TEST_END };

#endif
