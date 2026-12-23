/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * parser_sweeps.c - Parser checks shared by the fault injection tests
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


struct sweep_pass {
  int count;
  const parser_sweep* extra;
};

static void
sweep_statement(void* data, raptor_statement* statement)
{
  struct sweep_pass* pass = (struct sweep_pass*)data;
  pass->count++;
  if(pass->extra && pass->extra->handler)
    pass->extra->handler(pass->extra->data, statement);
}

/* Split the input across token and element boundaries.  Always send EOF
 * after a successful start, even when a data chunk failed.  On the pass
 * with no injected fault, @extra can check the output as well as the
 * return code so a parser that silently drops the rest of its input
 * cannot pass. */
int
sweep_parser(raptor_world* world, const char* name, const unsigned char* doc,
             const parser_sweep* extra)
{
  int index;
  size_t len = strlen((const char*)doc);
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  if(!base)
    return 1;
  for(index = 1; ; index++) {
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc;
    int started;
    struct sweep_pass pass;
    size_t offset;
    if(!parser) {
      raptor_free_uri(base);
      return 1;
    }
    pass.count = 0;
    pass.extra = extra;
    if(extra && extra->data)
      memset(extra->data, 0, extra->size);
    raptor_parser_set_statement_handler(parser, &pass, sweep_statement);
    if(extra && extra->option >= 0)
      raptor_parser_set_option(parser, (raptor_option)extra->option, NULL, 1);
    logs = injected = 0;
    remaining = index;
    rc = raptor_parser_parse_start(parser, base);
    started = !rc;
    if(!rc) {
      int chunk_rc = 0;
      int unreported;
      int before;
      for(offset = 0; offset < len && !chunk_rc && !injected;) {
        size_t n = len - offset;
        if(n > 127)
          n = 127;
        chunk_rc = raptor_parser_parse_chunk(parser, doc + offset, n, 0);
        offset += n;
      }
      /* The call in which an allocation failed must say so itself: a
       * caller told to carry on would send the rest of its input.  The
       * EOF after a failed chunk is judged on its own, and must fail
       * without delivering anything more. */
      unreported = injected && !chunk_rc;
      before = pass.count;
      rc = raptor_parser_parse_chunk(parser, NULL, 0, 1);
      if(unreported || (chunk_rc && (!rc || pass.count != before))) {
        remaining = 0;
        fprintf(stderr, "%s parse failure at allocation %d was %s\n", name,
                index, unreported ? "not reported where it happened" :
                                    "lost at EOF");
        raptor_free_parser(parser);
        raptor_free_uri(base);
        return 1;
      }
    }
    remaining = 0;
    if(rc && started) {
      /* A failure in any chunk, or in the work done after the last
       * one, must stay failed and deliver nothing more. */
      int before = pass.count;
      if(!raptor_parser_parse_chunk(parser, NULL, 0, 1) || pass.count != before) {
        fprintf(stderr, "%s parse failure at allocation %d was not latched\n",
                name, index);
        raptor_free_parser(parser);
        raptor_free_uri(base);
        return 1;
      }
    }
    /* Restarting RSS also exercises cleanup of data on open SAX elements. */
    if(rc && !strcmp(name, "rss-tag-soup"))
      raptor_parser_parse_start(parser, base);
    raptor_free_parser(parser);
    if(!injected && extra && extra->check && extra->check(extra->data, pass.count))
      rc = 1;
    if(logs || !!rc != injected) {
      fprintf(stderr, "%s parse failed at allocation %d (rc %d logs %d)\n",
              name, index, rc, logs);
      raptor_free_uri(base);
      return 1;
    }
    if(!injected)
      break;
  }
  raptor_free_uri(base);
  return 0;
}


/* Both RDF/XML literals and XHTML in Atom require a nested XML writer.
 * Target its namespace operations after the outer parser has started. */
int
check_writer_parser(raptor_world* world, const char* name, const unsigned char* doc)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  int failed = 0;
  int mode;

  for(mode = 0; mode < 4; mode++) {
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc;

    if(!parser || !base) {
      if(parser)
        raptor_free_parser(parser);
      failed = 1;
      break;
    }
    injected = logs = 0;
    /* Fail the first allocation of the start, which is the SAX
     * namespace table unless the parser prepares something of its own
     * before it, then the writer's own namespace stack and namespace
     * formatting inside an XML literal.  Finally parse normally. */
    remaining = mode == 0;
    rc = raptor_parser_parse_start(parser, base);
    remaining = 0;
    if(!rc) {
      armed.namespaces = mode == 1;
      armed.format = mode == 2;
      rc = raptor_parser_parse_chunk(parser, doc, strlen((const char*)doc), 1);
      armed.namespaces = armed.format = 0;
    }
    raptor_free_parser(parser);
    if(logs || !!rc != injected || injected != (mode != 3)) {
      fprintf(stderr, "%s parser mode %d failed (rc %d injected %d logs %d)\n",
              name, mode, rc, injected, logs);
      failed = 1;
    }
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* Input that is cut short must be diagnosed, but not when an allocation
 * failed first.  The failures of the parsers built on SAX2 come from
 * handlers that libxml calls part way through the single chunk.  The rest
 * of that chunk is cut short, which libxml must not get to report.
 *
 * One allocation is for the message of that diagnostic itself.  The
 * input is cut short all the same when that one fails, and the pass says
 * so in the words of libxml alone: see check_late_logs(). */
int
check_truncated_parse(raptor_world* world, const char* name,
                      const unsigned char* doc)
{
  raptor_uri* base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  size_t len = strlen((const char*)doc);
  char expected[sizeof(log_text)];
  int index;
  int failed = 1;

  /* The first pass, at index 0, has no failure */
  for(index = 0; base; index++) {
    raptor_parser* parser = raptor_new_parser(world, name);
    int rc;
    if(!parser)
      break;
    logs = injected = late_logs = 0;
    log_text[0] = '\0';
    rc = raptor_parser_parse_start(parser, base);
    if(!rc) {
      remaining = index;
      rc = raptor_parser_parse_chunk(parser, doc, len, 1);
      remaining = 0;
    }
    raptor_free_parser(parser);
    if(!index) {
      if(!rc || logs != 1)
        break;
      strcpy(expected, log_text);
      continue;
    }
    if(!injected) {
      failed = !rc || logs != 1 || index == 1;
      break;
    }
    if(!rc || check_late_logs(expected)) {
      fprintf(stderr, "Truncated %s allocation %d rc %d logs %d\n",
              name, index, rc, logs);
      break;
    }
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}
