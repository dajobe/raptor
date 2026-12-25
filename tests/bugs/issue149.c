/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue149.c - Raptor test for GitHub issue 149
 * GraphViz DOT serializer crashes on a namespace declared with no URI
 *
 * A namespace with no URI, such as the RDF/XML parser reports for
 * xmlns="", cannot shorten any URI.  The serializer must ignore it, and
 * it must not stop a later declaration of a real default namespace.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define EX_NS "http://example.org/ns#"
#define DEFAULT_NS "http://example.org/default#"

static const char rdfxml_content[] =
  "<?xml version=\"1.0\"?>\n"
  "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\" xmlns=\"\">\n"
  "  <rdf:Description rdf:about=\"http://example.org/s\">\n"
  "    <p xmlns=\"" EX_NS "\">o</p>\n"
  "  </rdf:Description>\n"
  "</rdf:RDF>\n";

typedef struct {
  raptor_serializer *serializer;
  int empty_namespaces;
  int statements;
  int failures;
} parse_state;

static void
issue149_log_handler(void *user_data, raptor_log_message *message)
{
  if(message->level >= RAPTOR_LOG_LEVEL_WARN)
    (*(int*)user_data)++;
}

static int
check_rc(const char *what, int rc, int expected)
{
  if(rc == expected)
    return 0;
  fprintf(stderr, "%s returned %d, expected %d\n", what, rc, expected);
  return 1;
}

static int
check_contains(const char *name, const char *document, const char *expected)
{
  if(document && strstr(document, expected))
    return 0;
  fprintf(stderr, "%s: did not find\n%s\nin document\n%s\n", name, expected,
          document ? document : "(missing)");
  return 1;
}

static int
test_set_namespace(raptor_world *world, int *logs)
{
  raptor_serializer *serializer = raptor_new_serializer(world, "dot");
  raptor_uri *ex_uri = raptor_new_uri(world, (const unsigned char*)EX_NS);
  raptor_uri *default_uri = raptor_new_uri(world,
                                           (const unsigned char*)DEFAULT_NS);
  raptor_statement statement;
  void *document = NULL;
  int failures = 0;

  raptor_statement_init(&statement, world);
  statement.subject = raptor_new_term_from_uri_string(
      world, (const unsigned char*)EX_NS "s");
  statement.predicate = raptor_new_term_from_uri_string(
      world, (const unsigned char*)DEFAULT_NS "p");
  statement.object = raptor_new_term_from_uri_string(
      world, (const unsigned char*)EX_NS "o");

  if(!serializer || !ex_uri || !default_uri || !statement.subject ||
     !statement.predicate || !statement.object) {
    fprintf(stderr, "Failed to create the test objects\n");
    failures = 1;
    goto tidy;
  }

  *logs = 0;
  failures += check_rc("start",
      raptor_serializer_start_to_string(serializer, NULL, &document, NULL), 0);
  failures += check_rc("no prefix, no URI",
      raptor_serializer_set_namespace(serializer, NULL, NULL), 0);
  failures += check_rc("no prefix, no URI again",
      raptor_serializer_set_namespace(serializer, NULL, NULL), 0);
  failures += check_rc("log count", *logs, 0);

  /* A prefix cannot be bound to no URI: that is a reported error */
  failures += check_rc("prefix, no URI",
      raptor_serializer_set_namespace(serializer, NULL,
                                      (const unsigned char*)"ex"), 1);
  failures += check_rc("log count for a prefix with no URI", *logs, 1);

  *logs = 0;
  failures += check_rc("prefix, URI",
      raptor_serializer_set_namespace(serializer, ex_uri,
                                      (const unsigned char*)"ex"), 0);
  failures += check_rc("no prefix, URI",
      raptor_serializer_set_namespace(serializer, default_uri, NULL), 0);
  failures += check_rc("statement",
      raptor_serializer_serialize_statement(serializer, &statement), 0);
  failures += check_rc("end", raptor_serializer_serialize_end(serializer), 0);
  failures += check_rc("log count after the document", *logs, 0);

  failures += check_contains("set_namespace", (const char*)document,
                             "\t\"R" EX_NS "s\" -> \"R" EX_NS "o\""
                             " [ label=\":p\" ];\n");
  failures += check_contains("set_namespace", (const char*)document,
                             "Namespaces:\\nex: " EX_NS "\\n"
                             ": " DEFAULT_NS "\\n\";\n");

  tidy:
  raptor_statement_clear(&statement);
  if(serializer)
    raptor_free_serializer(serializer);
  if(document)
    raptor_free_memory(document);
  if(default_uri)
    raptor_free_uri(default_uri);
  if(ex_uri)
    raptor_free_uri(ex_uri);

  return failures;
}

static void
issue149_namespace_handler(void *user_data, raptor_namespace *nspace)
{
  parse_state *state = (parse_state*)user_data;

  if(!raptor_namespace_get_uri(nspace))
    state->empty_namespaces++;
  state->failures += check_rc("set_namespace_from_namespace",
      raptor_serializer_set_namespace_from_namespace(state->serializer,
                                                     nspace), 0);
}

static void
issue149_statement_handler(void *user_data, raptor_statement *statement)
{
  parse_state *state = (parse_state*)user_data;

  state->statements++;
  state->failures += check_rc("parsed statement",
      raptor_serializer_serialize_statement(state->serializer, statement), 0);
}

static int
test_rdfxml(raptor_world *world, int *logs)
{
  raptor_uri *base_uri = raptor_new_uri(world,
      (const unsigned char*)"http://example.org/");
  raptor_parser *parser = raptor_new_parser(world, "rdfxml");
  parse_state state = { NULL, 0, 0, 0 };
  void *document = NULL;
  int failures = 0;

  state.serializer = raptor_new_serializer(world, "dot");
  if(!base_uri || !parser || !state.serializer) {
    fprintf(stderr, "Failed to create the RDF/XML test objects\n");
    failures = 1;
    goto tidy;
  }

  *logs = 0;
  raptor_parser_set_namespace_handler(parser, &state,
                                      issue149_namespace_handler);
  raptor_parser_set_statement_handler(parser, &state,
                                      issue149_statement_handler);

  failures += check_rc("RDF/XML document start",
      raptor_serializer_start_to_string(state.serializer, base_uri,
                                        &document, NULL), 0);
  failures += check_rc("RDF/XML parse start",
      raptor_parser_parse_start(parser, base_uri), 0);
  failures += check_rc("RDF/XML parse",
      raptor_parser_parse_chunk(parser, (const unsigned char*)rdfxml_content,
                                strlen(rdfxml_content), 1), 0);
  failures += check_rc("RDF/XML document end",
      raptor_serializer_serialize_end(state.serializer), 0);
  failures += state.failures;
  failures += check_rc("RDF/XML log count", *logs, 0);
  failures += check_rc("namespaces with no URI", state.empty_namespaces, 1);
  failures += check_rc("statement count", state.statements, 1);

  failures += check_contains("RDF/XML", (const char*)document,
      "\t\"Rhttp://example.org/s\" -> \"Lo\" [ label=\":p\" ];\n");
  failures += check_contains("RDF/XML", (const char*)document,
      "Namespaces:\\n"
      "rdf: http://www.w3.org/1999/02/22-rdf-syntax-ns#\\n"
      ": " EX_NS "\\n\";\n");

  tidy:
  if(state.serializer)
    raptor_free_serializer(state.serializer);
  if(document)
    raptor_free_memory(document);
  if(parser)
    raptor_free_parser(parser);
  if(base_uri)
    raptor_free_uri(base_uri);

  return failures;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  int logs = 0;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;
  raptor_world_set_log_handler(world, &logs, issue149_log_handler);

  if(!raptor_world_is_serializer_name(world, "dot"))
    fprintf(stderr, "Skipping: the dot serializer is not built\n");
  else {
    failures += test_set_namespace(world, &logs);
    if(raptor_world_is_parser_name(world, "rdfxml"))
      failures += test_rdfxml(world, &logs);
    else
      fprintf(stderr, "Skipping part: the RDF/XML parser is not built\n");
  }

  raptor_free_world(world);

  return failures;
}
