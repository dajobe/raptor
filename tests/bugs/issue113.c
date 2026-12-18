/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue113.c - RDF/XML islands in SVG metadata.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define SVG "<s:svg xmlns:s='http://www.w3.org/2000/svg'" \
            " xmlns:r='http://www.w3.org/1999/02/22-rdf-syntax-ns#'" \
            " xmlns:p='urn:p:' xml:base='a/' xml:lang='FR'>"

static const unsigned char document[] =
  SVG
  "<s:metadata xml:base='b/'><r:RDF xml:base='../c/'>"
  "<r:Description r:about='src'>"
  "<p:name>A &amp; <![CDATA[B]]></p:name><p:link r:nodeID='same'/>"
  "</r:Description>"
  "<r:Description r:nodeID='same'><p:link r:resource='dest'/></r:Description>"
  "</r:RDF>"
  "<r:RDF><r:Description r:nodeID='same'>"
  "<p:name xml:lang='de'>test</p:name>"
  "<p:markup r:parseType='Literal'>"
  "<s:metadata><r:RDF><s:desc property='p:wrong'>literal only</s:desc>"
  "</r:RDF></s:metadata>"
  "</p:markup></r:Description></r:RDF>"
  "</s:metadata>"
  "<s:desc about='[_:rxml1_same]' property='p:name'>host</s:desc>"
  "<s:desc about='last' property='p:name'>after</s:desc>"
  /* Neither a matching local name nor an arbitrary SVG child suffices. */
  "<p:metadata><r:RDF><r:Description><p:name>wrong</p:name>"
  "</r:Description></r:RDF></p:metadata>"
  "<s:metadata><p:RDF><r:Description><p:name>wrong</p:name>"
  "</r:Description></p:RDF></s:metadata></s:svg>";

#define STATEMENTS 7

typedef struct {
  raptor_statement* statements[STATEMENTS];
  int count;
  int starts;
  int ends;
} result;

static void
collect(void* data, raptor_statement* s)
{
  result* r = (result*)data;
  if(r->count < STATEMENTS)
    r->statements[r->count] = raptor_statement_copy(s);
  r->count++;
}

static void
mark(void* data, raptor_uri* graph, int flags)
{
  result* r = (result*)data;
  (void)graph;
  if(flags & RAPTOR_GRAPH_MARK_START)
    r->starts++;
  else
    r->ends++;
}

static int
uri_is(raptor_term* term, const char* value)
{
  return term->type == RAPTOR_TERM_TYPE_URI &&
         !strcmp((const char*)raptor_uri_as_string(term->value.uri), value);
}

static int
literal_is(raptor_term* term, const char* value, const char* language)
{
  return term->type == RAPTOR_TERM_TYPE_LITERAL &&
         !strcmp((const char*)term->value.literal.string, value) &&
         term->value.literal.language &&
         !strcmp((const char*)term->value.literal.language, language);
}

static void
clear_result(raptor_parser* parser, result* r)
{
  int i;
  raptor_parser_set_statement_handler(parser, NULL, NULL);
  raptor_parser_set_graph_mark_handler(parser, NULL, NULL);
  for(i = 0; i < STATEMENTS; i++)
    if(r->statements[i])
      raptor_free_statement(r->statements[i]);
}

static int
check(raptor_parser* parser, raptor_uri* base, int rdfxml)
{
  result r = { { NULL }, 0, 0, 0 };
  raptor_statement** s = r.statements;
  int host = rdfxml ? 5 : 0;
  size_t i;
  int failed;

  raptor_parser_set_statement_handler(parser, &r, collect);
  raptor_parser_set_graph_mark_handler(parser, &r, mark);
  failed = raptor_parser_parse_start(parser, base);
  for(i = 0; !failed && i < sizeof(document) - 1; i++)
    failed = raptor_parser_parse_chunk(parser, document + i, 1,
                                       i == sizeof(document) - 2);
  failed |= r.count != host + 2 || r.starts != 1 || r.ends != 1 ||
            raptor_parser_get_error_count(parser);
  if(!failed)
    failed = s[host]->subject->type != RAPTOR_TERM_TYPE_BLANK ||
             !literal_is(s[host]->object, "host", "fr") ||
             !uri_is(s[host + 1]->subject, "http://example.org/a/last") ||
             !literal_is(s[host + 1]->object, "after", "fr");
  if(!failed && rdfxml)
    failed = !uri_is(s[0]->subject, "http://example.org/a/c/src") ||
             !uri_is(s[0]->predicate, "urn:p:name") ||
             !literal_is(s[0]->object, "A & B", "fr") ||
             !raptor_term_equals(s[0]->subject, s[1]->subject) ||
             s[1]->object->type != RAPTOR_TERM_TYPE_BLANK ||
             !raptor_term_equals(s[1]->object, s[2]->subject) ||
             !uri_is(s[2]->object, "http://example.org/a/c/dest") ||
             s[3]->subject->type != RAPTOR_TERM_TYPE_BLANK ||
             !literal_is(s[3]->object, "test", "de") ||
             !raptor_term_equals(s[3]->subject, s[4]->subject) ||
             !uri_is(s[4]->predicate, "urn:p:markup") ||
             s[4]->object->type != RAPTOR_TERM_TYPE_LITERAL ||
             !strstr((const char*)s[4]->object->value.literal.string, "literal only") ||
             raptor_term_equals(s[2]->subject, s[3]->subject) ||
             raptor_term_equals(s[2]->subject, s[host]->subject) ||
             raptor_term_equals(s[3]->subject, s[host]->subject);

  clear_result(parser, &r);
  return failed;
}

static int
check_metadata_language(raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char doc[] =
    "<html xmlns='http://www.w3.org/1999/xhtml' lang='fr' xmlns:p='urn:p:'"
    " xmlns:r='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<body><svg xmlns='http://www.w3.org/2000/svg'>"
    "<metadata property='p:a' datatype='r:XMLLiteral'><r:RDF/></metadata>"
    "<metadata property='p:b' datatype='r:XMLLiteral'>"
    "<r:RDF xml:lang='de'/></metadata>"
    "<metadata property='p:c' datatype='r:HTML'><r:RDF/></metadata>"
    "</svg></body></html>";
  result r = { { NULL }, 0, 0, 0 };
  int failed;
  int i;

  raptor_parser_set_statement_handler(parser, &r, collect);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
           r.count != 3;
  if(!failed)
    failed = r.statements[2]->object->type != RAPTOR_TERM_TYPE_LITERAL ||
             !strstr((const char*)r.statements[2]->object->value.literal.string,
                     "<r:RDF></r:RDF>");
  for(i = 0; !failed && i < 2; i++) {
    raptor_term* term = r.statements[i]->object;
    const char* lang = term->type == RAPTOR_TERM_TYPE_LITERAL ?
      strstr((const char*)term->value.literal.string, "xml:lang=") : NULL;
    const char* expected = i ? "xml:lang=\"de\"" : "xml:lang=\"fr\"";
    failed = !lang || strstr(lang, expected) != lang || strstr(lang + 1, "xml:lang=");
  }
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "Incorrect language on embedded RDF/XML literal\n");
  return failed;
}

/* The XML literal, plain literal and enclosing HTML literals all contain
 * the same metadata. Only the RDF/XML grammar may interpret its elements. */
#define LITERALS SVG \
  "<s:g about='outer' property='p:plain' datatype=''>A" \
  "<s:g property='p:xml' datatype='r:XMLLiteral'>" \
  "<s:metadata><r:RDF xmlns:q='urn:q:'><r:Description r:about='inner'>" \
  "<q:value r:parseType='Literal'><s:desc property='p:wrong'>" \
  "v&amp;<![CDATA[<]]></s:desc><!--note--></q:value>" \
  "</r:Description></r:RDF></s:metadata></s:g>B</s:g></s:svg>"

static int
check_literals(raptor_parser* parser, raptor_uri* base, int rdfxml, int html)
{
  static const unsigned char svg_doc[] = LITERALS;
  static const unsigned char html_doc[] =
    "<html xmlns='http://www.w3.org/1999/xhtml' xmlns:p='urn:p:'"
    " xmlns:r='http://www.w3.org/1999/02/22-rdf-syntax-ns#'><body>"
    "<div property='p:html' datatype='r:HTML'>X"
    "<span property='p:nested' datatype='r:HTML'>" LITERALS
    "</span>Y</div></body></html>";
  const unsigned char* doc = html ? html_doc : svg_doc;
  size_t len = html ? sizeof(html_doc) - 1 : sizeof(svg_doc) - 1;
  result r = { { NULL }, 0, 0, 0 };
  raptor_statement** host = r.statements + rdfxml;
  int failed;
  int i;

  raptor_parser_set_statement_handler(parser, &r, collect);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, len, 1) ||
           raptor_parser_get_error_count(parser) ||
           r.count != rdfxml + (html ? 4 : 2);
  if(!failed && rdfxml)
    failed = !uri_is(r.statements[0]->subject, "http://example.org/a/inner") ||
             !uri_is(r.statements[0]->predicate, "urn:q:value");
  if(!failed)
    failed = !uri_is(host[0]->predicate, "urn:p:xml") ||
             host[0]->object->type != RAPTOR_TERM_TYPE_LITERAL ||
             !strstr((const char*)host[0]->object->value.literal.string,
                     "<r:RDF xmlns:q=\"urn:q:\"><r:Description r:about=\"inner\">"
                     "<q:value r:parseType=\"Literal\"><s:desc property=\"p:wrong\">"
                     "v&amp;&lt;</s:desc></q:value></r:Description></r:RDF></s:metadata>") ||
             !uri_is(host[1]->predicate, "urn:p:plain") ||
             !literal_is(host[1]->object, "Av&<B", "fr");
  for(i = 2; !failed && html && i < 4; i++)
    failed = !uri_is(host[i]->predicate, i == 2 ? "urn:p:nested" : "urn:p:html") ||
             host[i]->object->type != RAPTOR_TERM_TYPE_LITERAL ||
             !strstr((const char*)host[i]->object->value.literal.string,
                     "<desc property=\"p:wrong\">v&amp;&lt;</desc><!--note-->"
                     "</q:value></r:Description></r:RDF></metadata>");
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "Failed %s ancestor literals, got %d statements\n",
            html ? "HTML" : "SVG", r.count);
  return failed;
}

typedef struct {
  raptor_parser* parser;
  int starts;
  int statements;
  int allocations;
} stop_state;

static unsigned char*
fail_blank(void* data, unsigned char* id)
{
  stop_state* state = (stop_state*)data;
  state->allocations++;
  if(id)
    raptor_free_memory(id);
  return NULL;
}

static void
abort_graph(void* data, raptor_uri* graph, int flags)
{
  stop_state* state = (stop_state*)data;
  (void)graph;
  if(flags & RAPTOR_GRAPH_MARK_START) {
    state->starts++;
    raptor_parser_parse_abort(state->parser);
  }
}

static void
count_statement(void* data, raptor_statement* statement)
{
  stop_state* state = (stop_state*)data;
  (void)statement;
  state->statements++;
}

/* A failed blank node allocation must stop the host. Conversely, aborting
 * on graph start must stop the child before its first blank node. */
static int
check_stop(raptor_world* world, raptor_parser* parser, raptor_uri* base,
           int abort_on_start)
{
  static const unsigned char input[] =
    SVG "<s:metadata><r:RDF>"
    "<r:Description r:about='x'><p:name>first</p:name></r:Description>"
    "<r:Description/></r:RDF>"
    "<r:RDF><r:Description/></r:RDF></s:metadata>"
    "<s:desc property='p:name'>after</s:desc></s:svg>";
  stop_state state = { parser, 0, 0, 0 };
  int rc;

  if(raptor_parser_parse_start(parser, base))
    return 1;
  raptor_world_set_generate_bnodeid_handler(world, &state, fail_blank);
  raptor_parser_set_statement_handler(parser, &state, count_statement);
  if(abort_on_start)
    raptor_parser_set_graph_mark_handler(parser, &state, abort_graph);
  rc = raptor_parser_parse_chunk(parser, input, sizeof(input) - 1, 1);
  raptor_world_set_generate_bnodeid_handler(world, NULL, NULL);
  raptor_parser_set_statement_handler(parser, NULL, NULL);
  raptor_parser_set_graph_mark_handler(parser, NULL, NULL);
  if(!rc || state.starts != abort_on_start ||
     state.statements != !abort_on_start || state.allocations != !abort_on_start) {
    fprintf(stderr, "%s abort_on_start=%d: rc=%d starts=%d statements=%d blanks=%d\n",
            raptor_parser_get_name(parser), abort_on_start, rc, state.starts,
            state.statements, state.allocations);
    return 1;
  }
  return 0;
}

static void
check_location(void* data, raptor_log_message* message)
{
  int* located = (int*)data;
  raptor_locator* loc = message->locator;
  if(message->level == RAPTOR_LOG_LEVEL_ERROR && loc && loc->file &&
     !strcmp(loc->file, "source.svg") && loc->uri &&
     !strcmp(raptor_locator_uri(loc), "urn:test:source") && loc->line == 4)
    (*located)++;
}

typedef struct {
  raptor_parser* parser;
  int line;
  int errors;
} callback_location;

static void
record_location(void* data, raptor_statement* statement)
{
  callback_location* seen = (callback_location*)data;
  (void)statement;
  seen->line = raptor_parser_get_locator(seen->parser)->line;
  seen->errors = raptor_parser_get_error_count(seen->parser);
}

/* Conflicting subject attributes are reported before the statement.
 * The later duplicate ID depends on the parser option. */
static int
check_ids(raptor_world* world, raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char ids[] =
    SVG "<s:metadata><r:RDF>\n"
    "<r:Description r:ID='x' r:about='y'>\n"
    "<p:name>ok</p:name></r:Description>\n"
    "</r:RDF><r:RDF><r:Description r:ID='x'/>"
    "</r:RDF></s:metadata></s:svg>";
  callback_location seen = { parser, 0, 0 };
  int enabled;
  int located = 0;
  int failed = 0;
  raptor_uri* source = raptor_new_uri(world, (const unsigned char*)"urn:test:source");

  if(!source)
    return 1;
  raptor_world_set_log_handler(world, &located, check_location);
  raptor_parser_set_statement_handler(parser, &seen, record_location);
  for(enabled = 1; enabled >= 0; enabled--) {
    raptor_locator* loc;
    raptor_locator saved;
    if(raptor_parser_set_option(parser, RAPTOR_OPTION_CHECK_RDF_ID, NULL, enabled) ||
       raptor_parser_parse_start(parser, base)) {
      failed = 1;
      break;
    }
    loc = raptor_parser_get_locator(parser);
    saved = *loc;
    loc->file = "source.svg";
    loc->uri = source;
    seen.line = 0;
    failed |= raptor_parser_parse_chunk(parser, ids, sizeof(ids) - 1, 1) ||
              raptor_parser_get_error_count(parser) != seen.errors + enabled ||
              seen.line != 3 || !seen.errors;
    *loc = saved;
  }
  raptor_world_set_log_handler(world, NULL, NULL);
  raptor_parser_set_statement_handler(parser, NULL, NULL);
  raptor_free_uri(source);
  if(located != 1)
    fprintf(stderr, "%s lost the embedded error location\n",
            raptor_parser_get_name(parser));
  return failed || located != 1;
}

static void
abort_namespace(void* data, raptor_namespace* ns)
{
  const unsigned char* prefix = raptor_namespace_get_prefix(ns);
  if(prefix && !strcmp((const char*)prefix, "stop"))
    raptor_parser_parse_abort((raptor_parser*)data);
}

static void
abort_error(void* data, raptor_log_message* message)
{
  stop_state* state = (stop_state*)data;
  if(message->level == RAPTOR_LOG_LEVEL_ERROR) {
    state->starts++;
    if(raptor_parser_get_error_count(state->parser) != state->starts)
      state->starts = -1;
    raptor_parser_parse_abort(state->parser);
  }
}

static int
check_abort(raptor_world* world, raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char first[] =
    SVG "<s:metadata><r:RDF><r:Description r:about='x'>"
    "<p:name>first</p:name></r:Description>";
  static const unsigned char last[] =
    "<r:Description xmlns:stop='urn:stop:' r:ID='a' r:about='x'/>"
    "<r:Description/><r:Description r:ID='a'/></r:RDF></s:metadata></s:svg>";
  int mode;
  for(mode = 0; mode < 3; mode++) {
    stop_state state = { parser, 0, 0, 0 };
    int rc;
    if(raptor_parser_parse_start(parser, base))
      return 1;
    raptor_parser_set_statement_handler(parser, &state, count_statement);
    raptor_world_set_generate_bnodeid_handler(world, &state, fail_blank);
    raptor_world_set_log_handler(world, &state, abort_error);
    if(mode == 1)
      raptor_parser_set_namespace_handler(parser, parser, abort_namespace);
    rc = raptor_parser_parse_chunk(parser, first, sizeof(first) - 1, 0);
    /* Flush libxml's initial push buffer before aborting mid-block. */
    if(!rc) {
      unsigned char padding[1024];
      memset(padding, 32, sizeof(padding));
      rc = raptor_parser_parse_chunk(parser, padding, sizeof(padding), 0);
    }
    if(!mode)
      raptor_parser_parse_abort(parser);
    rc = !rc && raptor_parser_parse_chunk(parser, last, sizeof(last) - 1, 1);
    raptor_parser_set_namespace_handler(parser, NULL, NULL);
    raptor_parser_set_statement_handler(parser, NULL, NULL);
    raptor_world_set_log_handler(world, NULL, NULL);
    raptor_world_set_generate_bnodeid_handler(world, NULL, NULL);
    if(!rc || state.statements != 1 || state.allocations ||
       state.starts != (mode == 2)) {
      fprintf(stderr, "Abort %d: stopped=%d statements=%d blanks=%d errors=%d\n",
              mode, rc, state.statements, state.allocations, state.starts);
      return 1;
    }
  }
  return 0;
}

static int
reject_file(void* data, raptor_uri* uri)
{
  if(!strcmp((const char*)raptor_uri_as_string(uri), "file:///issue113.txt"))
    (*(int*)data)++;
  return 1;
}

static int
check_filter(raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char doc[] =
    "<!DOCTYPE s:svg [<!ENTITY local SYSTEM 'file:///issue113.txt'>]>"
    SVG "<s:desc property='p:name'>before&local;after</s:desc></s:svg>";
  int calls = 0;
  int failed;
  raptor_parser_set_uri_filter(parser, reject_file, &calls);
  failed = raptor_parser_set_option(parser, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES,
                                    NULL, 1) ||
           raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) || !calls;
  raptor_parser_set_uri_filter(parser, NULL, NULL);
  raptor_parser_set_option(parser, RAPTOR_OPTION_LOAD_EXTERNAL_ENTITIES, NULL, 0);
  if(failed)
    fprintf(stderr, "RDFa entity filter calls: %d\n", calls);
  return failed;
}

static int
check_scope(raptor_parser* parser, raptor_uri* base, int rdfxml)
{
  static const unsigned char doc[] =
    SVG "<s:foreignObject><div xmlns='http://www.w3.org/1999/xhtml' xml:base='b/'>"
    "<s:svg><s:desc about='x' property='p:v'>inner</s:desc>"
    "<s:metadata><RDF xmlns='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
    "<Description r:about='x'><p:v>embedded</p:v></Description>"
    "</RDF></s:metadata></s:svg></div></s:foreignObject></s:svg>";
  result r = { { NULL }, 0, 0, 0 };
  int failed;
  raptor_parser_set_statement_handler(parser, &r, collect);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
           r.count != 1 + rdfxml ||
           !uri_is(r.statements[0]->subject, "http://example.org/a/b/x") ||
           (rdfxml && !raptor_term_equals(r.statements[0]->subject,
                                          r.statements[1]->subject));
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "Incorrect inherited SVG base\n");
  return failed;
}

/* RDFa prefix mappings can shadow CURIEs, never XML names. */
static int
check_prefix_scope(raptor_parser* parser, raptor_uri* base, int rdfxml)
{
  static const unsigned char doc[] =
    SVG "<s:g prefix='r: http://www.w3.org/1999/02/22-rdf-syntax-ns# p: urn:p:'>"
    "<s:metadata><r:RDF><r:Description r:about='x'><p:v>A</p:v>"
    "</r:Description></r:RDF></s:metadata></s:g>"
    "<s:g prefix='r: urn:other: p: urn:host:'>"
    "<s:desc about='x' property='p:v'>host</s:desc>"
    "<s:metadata><r:RDF><r:Description r:about='x' p:v='B'/>"
    "</r:RDF></s:metadata></s:g>"
    "<s:metadata><r:RDF><r:Description r:about='x'><p:v>C</p:v>"
    "</r:Description></r:RDF></s:metadata>"
    "<s:desc about='x' property='p:v'>after</s:desc></s:svg>";
  result r = { { NULL }, 0, 0, 0 };
  int failed;
  int i;
  raptor_parser_set_statement_handler(parser, &r, collect);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
           raptor_parser_get_error_count(parser) || r.count != 2 + 3 * rdfxml;
  for(i = 0; !failed && i < r.count; i++)
    failed = !uri_is(r.statements[i]->predicate,
                     i == rdfxml ? "urn:host:v" : "urn:p:v") ||
             !uri_is(r.statements[i]->subject, "http://example.org/a/x");
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "RDFa prefix mapping changed XML names or escaped its scope\n");
  return failed;
}

/* More than 128 mappings remain active without copying a fixed-size
 * mapping table into each element. Check both kinds of shadowing. */
static int
check_prefix_stack(raptor_parser* parser, raptor_uri* base)
{
  static const char* predicates[] = {
    "urn:first:v", "urn:xml:v", "urn:inner:v", "urn:xml:v",
    "urn:first:v", "urn:last:v", "urn:p:v"
  };
  static const char tail[] =
    "last: urn:last:'><s:desc property='p:v'>1</s:desc>"
    "<s:g xmlns:p='urn:xml:'><s:desc property='p:v'>2</s:desc>"
    "<s:desc prefix='p: urn:inner:' property='p:v'>3</s:desc>"
    "<s:desc property='p:v'>4</s:desc></s:g>"
    "<s:desc property='p:v'>5</s:desc>"
    "<s:desc property='last:v'>6</s:desc></s:g>"
    "<s:desc property='p:v'>7</s:desc></s:svg>";
  char doc[4096] = SVG "<s:g prefix='p: urn:first: ";
  result r = { { NULL }, 0, 0, 0 };
  size_t len = strlen(doc);
  int i;
  int failed;
  for(i = 0; i < 130; i++) {
    int written = raptor_snprintf(doc + len, sizeof(doc) - len,
                                  "x%d: urn:x%d: ", i, i);
    if(written < 0 || (size_t)written >= sizeof(doc) - len)
      return 1;
    len += (size_t)written;
  }
  if(sizeof(tail) > sizeof(doc) - len)
    return 1;
  memcpy(doc + len, tail, sizeof(tail));
  raptor_parser_set_statement_handler(parser, &r, collect);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, (const unsigned char*)doc,
                                     len + sizeof(tail) - 1, 1) ||
           raptor_parser_get_error_count(parser) || r.count != STATEMENTS;
  for(i = 0; !failed && i < STATEMENTS; i++)
    failed = !uri_is(r.statements[i]->predicate, predicates[i]);
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "Nested XML and RDFa prefix scope mismatch\n");
  return failed;
}

static int
check_literal_namespaces(raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char doc[] =
    SVG "<s:g prefix='r: urn:wrong: s: urn:other: foo: urn:foo: xml: urn:bad:'>"
    "<s:metadata property='p:v' datatype='rdf:XMLLiteral'><r:RDF/>"
    "</s:metadata></s:g></s:svg>";
  result r = { { NULL }, 0, 0, 0 };
  int failed;
  raptor_parser_set_statement_handler(parser, &r, collect);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
           r.count != 1 || r.statements[0]->object->type != RAPTOR_TERM_TYPE_LITERAL;
  if(!failed) {
    const char* xml = (const char*)r.statements[0]->object->value.literal.string;
    failed = !strstr(xml, "xmlns:r=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"") ||
             !strstr(xml, "xmlns:s=\"http://www.w3.org/2000/svg\"") ||
             strstr(xml, "xmlns:foo=") || strstr(xml, "xmlns:xml=");
  }
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "RDFa prefix leaked into XML literal namespaces\n");
  return failed;
}

static void
record_error_line(void* data, raptor_log_message* message)
{
  if(message->level == RAPTOR_LOG_LEVEL_ERROR && message->locator)
    *(int*)data = message->locator->line;
}

static void
record_late_namespace(void* data, raptor_namespace* ns)
{
  const unsigned char* prefix = raptor_namespace_get_prefix(ns);
  if(prefix && !strcmp((const char*)prefix, "extra"))
    *(int*)data = 1;
}

/* Without RDF/XML, ignore the subtree even when only the initial RDFa
 * context binds rdf. Resume RDFa processing at the following sibling. */
static int
check_skipped_metadata(raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char doc[] =
    SVG "<s:metadata><rdf:RDF><s:desc property='p:ignored'>inside</s:desc>"
    "</rdf:RDF></s:metadata><s:desc about='x' property='p:v'>after</s:desc>"
    "</s:svg>";
  result r = { { NULL }, 0, 0, 0 };
  int failed;
  raptor_parser_set_statement_handler(parser, &r, collect);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
           raptor_parser_get_error_count(parser) || r.count != 1 ||
           !uri_is(r.statements[0]->predicate, "urn:p:v") ||
           !literal_is(r.statements[0]->object, "after", "fr");
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "Ignored metadata affected host RDFa processing\n");
  return failed;
}

static int
check_host_abort(raptor_world* world, raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char doc[] =
    SVG "<und:el about='x' typeof='p:T' vocab='urn:v:'/></s:svg>";
  stop_state state = { parser, 0, 0, 0 };
  callback_location seen = { parser, 0, 0 };
  int line = 0;
  int failed;

  /* Aborting on the diagnostic must suppress even start-tag triples. */
  raptor_world_set_log_handler(world, &state, abort_error);
  raptor_parser_set_statement_handler(parser, &state, count_statement);
  failed = raptor_parser_parse_start(parser, base) ||
           !raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
           state.starts != 1 || state.statements;

  /* On reuse without an abort, callbacks must see the current count. */
  raptor_world_set_log_handler(world, &line, record_error_line);
  raptor_parser_set_statement_handler(parser, &seen, record_location);
  failed |= raptor_parser_parse_start(parser, base) ||
            raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
            !line || seen.errors != 1;
  raptor_parser_set_statement_handler(parser, NULL, NULL);
  raptor_world_set_log_handler(world, NULL, NULL);
  if(failed)
    fprintf(stderr, "Host diagnostic order: %d early statements, %d errors seen\n",
            state.statements, seen.errors);
  return failed;
}

/* Invalid host markup gets diagnostics, but local names alone must not
 * cause an RDF/XML handoff or suppress subsequent host statements. */
static int
check_host_recovery(raptor_world* world, raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char doc[] =
    SVG "<s:g prefix='foo:'><s:desc prefix='ex: urn:ex: stray' property='ex:v'>"
    "first</s:desc></s:g>"
    "<s:metadata><cc:RDF><s:desc property='p:v'>second</s:desc></cc:RDF>"
    "</s:metadata><x:metadata><r:RDF><s:desc property='p:v'>third</s:desc>"
    "</r:RDF></x:metadata>"
    "<s:desc property='p:lit' datatype='r:XMLLiteral'>"
    "<und:el bad:attr='1'/></s:desc>"
    "<s:desc foo:property='p:ignored'>ignored</s:desc>"
    "<s:desc property='dc:title'>after</s:desc></s:svg>";
  result r = { { NULL }, 0, 0, 0 };
  int line = 0;
  int failed;
  raptor_parser_set_statement_handler(parser, &r, collect);
  raptor_world_set_log_handler(world, &line, record_error_line);
  failed = raptor_parser_parse_start(parser, base) ||
           raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1) ||
           !line || raptor_parser_get_warning_count(parser) != 2 ||
           r.count != 5 || !uri_is(r.statements[0]->predicate, "urn:ex:v") ||
           !literal_is(r.statements[1]->object, "second", "fr") ||
           !literal_is(r.statements[2]->object, "third", "fr") ||
           r.statements[3]->object->type != RAPTOR_TERM_TYPE_LITERAL ||
           !strstr((const char*)r.statements[3]->object->value.literal.string,
                   "<und:el ") ||
           !strstr((const char*)r.statements[3]->object->value.literal.string,
                   "bad:attr=\"1\"") ||
           !uri_is(r.statements[4]->predicate, "http://purl.org/dc/terms/title");
  raptor_world_set_log_handler(world, NULL, NULL);
  clear_result(parser, &r);
  if(failed)
    fprintf(stderr, "RDFa host recovery failed with %d statements\n", r.count);
  return failed;
}

/* An empty local name must never turn the namespace URI into a predicate.
 * XML readers may reject the input before it reaches the grammar. */
static int
check_empty_local_name(raptor_world* world, raptor_parser* parser, raptor_uri* base)
{
  static const unsigned char doc[] =
    SVG "<s:metadata><r:RDF><r:Description r:about='x' p:='1'>"
    "<p:>val</p:></r:Description></r:RDF></s:metadata></s:svg>";
  result r = { { NULL }, 0, 0, 0 };
  int line = 0;
  if(raptor_parser_parse_start(parser, base))
    return 1;
  raptor_world_set_log_handler(world, &line, record_error_line);
  raptor_parser_set_statement_handler(parser, &r, collect);
  raptor_parser_parse_chunk(parser, doc, sizeof(doc) - 1, 1);
  raptor_world_set_log_handler(world, NULL, NULL);
  clear_result(parser, &r);
  if(r.count)
    fprintf(stderr, "Empty local names produced %d statements\n", r.count);
  return r.count != 0;
}

static int
check_unbound(raptor_world* world, raptor_parser* parser, raptor_uri* base)
{
  static const char* docs[] = {
    SVG "\n<s:metadata>\n\n\n<rdf:RDF><rdf:Description rdf:about='x'><p:v>bad</p:v>"
        "</rdf:Description></rdf:RDF></s:metadata></s:svg>",
    SVG "<s:metadata><r:RDF><r:Description r:about='x'><dc:title>bad</dc:title>"
        "</r:Description><r:Description xmlns:extra='urn:extra:' r:about='y'/>"
        "</r:RDF></s:metadata></s:svg>",
    SVG "<s:metadata prefix='ex: urn:ex:'><r:RDF>"
        "<r:Description r:about='x' ex:v='bad'/></r:RDF></s:metadata></s:svg>"
  };
  size_t i;
  int errors = 0;
  for(i = 0; i < sizeof(docs) / sizeof(docs[0]); i++) {
    result r = { { NULL }, 0, 0, 0 };
    int failed;
    int line = 0;
    int late = 0;
    raptor_world_set_log_handler(world, &line, record_error_line);
    raptor_parser_set_namespace_handler(parser, &late, record_late_namespace);
    raptor_parser_set_statement_handler(parser, &r, collect);
    failed = raptor_parser_parse_start(parser, base) ||
             !raptor_parser_parse_chunk(parser, (const unsigned char*)docs[i],
                                        strlen(docs[i]), 1) ||
             !raptor_parser_get_error_count(parser) || r.count ||
             (i == 0 && line != 5) || late;
    raptor_parser_set_namespace_handler(parser, NULL, NULL);
    raptor_world_set_log_handler(world, NULL, NULL);
    clear_result(parser, &r);
    if(failed) {
      fprintf(stderr, "Namespace case %d: line=%d late callback=%d\n",
              (int)i, line, late);
      errors++;
    }
  }
  return errors != 0;
}

int
main(void)
{
  static const char* syntaxes[] = { "rdfa", "rdfa10", "rdfa11" };
  static const unsigned char partial[] =
    SVG "<s:g property='p:plain'><s:metadata><r:RDF><r:Description>"
    "<p:name>unfinished";
  raptor_world* world = raptor_new_world();
  raptor_uri* base;
  int failed = 0;
  size_t i;

  if(!world || raptor_world_open(world))
    return 1;
  base = raptor_new_uri(world, (const unsigned char*)"http://example.org/");
  for(i = 0; i < sizeof(syntaxes) / sizeof(syntaxes[0]); i++) {
    raptor_parser* parser = raptor_new_parser(world, syntaxes[i]);
    int rdfxml = raptor_world_is_parser_name(world, "rdfxml");
    if(!parser || !base)
      return 1;
    raptor_parser_set_option(parser, RAPTOR_OPTION_NO_NET, NULL, 1);
    raptor_parser_set_option(parser, RAPTOR_OPTION_NO_FILE, NULL, 1);
    failed |= check_filter(parser, base);
    failed |= check_scope(parser, base, rdfxml);
    failed |= check_literals(parser, base, rdfxml, 0);
    if(strcmp(syntaxes[i], "rdfa10")) {
      failed |= check_literals(parser, base, rdfxml, 1);
      failed |= check_metadata_language(parser, base);
      failed |= check_prefix_scope(parser, base, rdfxml);
      failed |= check_prefix_stack(parser, base);
      failed |= check_literal_namespaces(parser, base);
      failed |= check_host_recovery(world, parser, base);
      failed |= check_host_abort(world, parser, base);
      if(rdfxml)
        failed |= check_unbound(world, parser, base);
      else
        failed |= check_skipped_metadata(parser, base);
    }
    if(rdfxml) {
      failed |= check_empty_local_name(world, parser, base);
      failed |= check_abort(world, parser, base);
      failed |= check_stop(world, parser, base, 0);
      failed |= check_stop(world, parser, base, 1);
      failed |= check_ids(world, parser, base);
    }
    /* Restart while the embedded grammar still has elements open. */
    if(raptor_parser_parse_start(parser, base) ||
       raptor_parser_parse_chunk(parser, partial, sizeof(partial) - 1, 0) ||
       check(parser, base, rdfxml)) {
      fprintf(stderr, "%s failed SVG metadata checks\n", syntaxes[i]);
      failed = 1;
    }
    raptor_free_parser(parser);
  }
  raptor_free_uri(base);
  raptor_free_world(world);
  return failed;
}
