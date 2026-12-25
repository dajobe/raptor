/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue158.c - Raptor test for GitHub issue 158
 * raptor_new_serializer() crashes when given NULL for the default serializer
 *
 * A NULL name asks for the default serializer or parser, which is the
 * first one the world lists.  It must be the same as the one created with
 * the first name of that syntax, and must work.
 *
 * The default depends on which syntaxes are built.  A build with no
 * serializers or no parsers skips that half.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define DOCUMENT_URI "http://example.org/doc"
#define RDF_TYPE_URI "http://www.w3.org/1999/02/22-rdf-syntax-ns#type"
/* A type that the RSS serializers can write too */
#define OBJECT_URI "http://purl.org/rss/1.0/channel"

/* A document of one statement in each syntax that the test knows */
typedef struct {
  const char *name;
  const char *document;
} syntax_document;

#define NTRIPLES_DOCUMENT \
  "<" DOCUMENT_URI "> <" RDF_TYPE_URI "> <" OBJECT_URI "> .\n"

static const syntax_document documents[] = {
  { "rdfxml",
    "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
    "  <rdf:Description rdf:about=\"" DOCUMENT_URI "\">\n"
    "    <rdf:type rdf:resource=\"" OBJECT_URI "\"/>\n"
    "  </rdf:Description>\n"
    "</rdf:RDF>\n" },
  { "ntriples", NTRIPLES_DOCUMENT },
  { "nquads", NTRIPLES_DOCUMENT },
  { "turtle", NTRIPLES_DOCUMENT },
  { "trig", NTRIPLES_DOCUMENT }
};

typedef struct {
  int statements;
  int unexpected;
} parse_result;

static int
is_uri(raptor_term *term, const char *uri_string)
{
  return term && term->type == RAPTOR_TERM_TYPE_URI &&
         !strcmp((const char*)raptor_uri_as_string(term->value.uri),
                 uri_string);
}

static void
statement_handler(void *user_data, raptor_statement *statement)
{
  parse_result *result = (parse_result*)user_data;

  result->statements++;
  if(!is_uri(statement->subject, DOCUMENT_URI) ||
     !is_uri(statement->predicate, RDF_TYPE_URI) ||
     !is_uri(statement->object, OBJECT_URI))
    result->unexpected++;
}

/* Check the description of a default object against the first one that the
 * world lists.  Returns the first name or NULL if they do not match. */
static const char*
check_description(const char *what,
                  const raptor_syntax_description *description,
                  const raptor_syntax_description *first)
{
  if(!description || !description->names || !description->names[0]) {
    fprintf(stderr, "default %s: has no name\n", what);
    return NULL;
  }
  if(!first || !first->names || !first->names[0] ||
     strcmp(description->names[0], first->names[0])) {
    fprintf(stderr, "default %s: '%s' is not the first one listed\n", what,
            description->names[0]);
    return NULL;
  }
  return description->names[0];
}

/* Write a document of one statement to a new string */
static int
write_document(raptor_world *world, raptor_serializer *serializer,
               raptor_uri *base_uri, void **string_p, size_t *length_p)
{
  raptor_statement statement;
  int rc;

  if(raptor_serializer_start_to_string(serializer, base_uri, string_p,
                                       length_p))
    return 1;

  raptor_statement_init(&statement, world);
  statement.subject =
    raptor_new_term_from_uri_string(world, (const unsigned char*)DOCUMENT_URI);
  statement.predicate =
    raptor_new_term_from_uri_string(world, (const unsigned char*)RDF_TYPE_URI);
  statement.object =
    raptor_new_term_from_uri_string(world, (const unsigned char*)OBJECT_URI);
  rc = !statement.subject || !statement.predicate || !statement.object ||
       raptor_serializer_serialize_statement(serializer, &statement) ||
       raptor_serializer_serialize_end(serializer);
  raptor_statement_clear(&statement);

  return rc || !*string_p || !*length_p;
}

static int
test_default_serializer(raptor_world *world, raptor_uri *base_uri)
{
  raptor_serializer *serializer;
  raptor_serializer *named_serializer = NULL;
  const char *name;
  void *string = NULL;
  void *named_string = NULL;
  size_t length = 0;
  size_t named_length = 0;
  int failures = 0;

  if(!raptor_world_get_serializers_count(world)) {
    fprintf(stderr, "Skipping the default serializer: none are built\n");
    return 0;
  }

  serializer = raptor_new_serializer(world, NULL);
  if(!serializer) {
    fprintf(stderr, "failed to create the default serializer\n");
    return 1;
  }

  name = check_description("serializer",
                           raptor_serializer_get_description(serializer),
                           raptor_world_get_serializer_description(world, 0));
  if(!name) {
    failures++;
    goto tidy;
  }
  if(!raptor_world_is_serializer_name(world, name)) {
    fprintf(stderr, "default serializer: name '%s' is not known\n", name);
    failures++;
  }

  named_serializer = raptor_new_serializer(world, name);
  if(!named_serializer) {
    fprintf(stderr, "failed to create the %s serializer\n", name);
    failures++;
    goto tidy;
  }

  if(write_document(world, serializer, base_uri, &string, &length) ||
     write_document(world, named_serializer, base_uri, &named_string,
                    &named_length)) {
    fprintf(stderr, "%s: failed to write a document\n", name);
    failures++;
  } else if(length != named_length || memcmp(string, named_string, length)) {
    fprintf(stderr, "%s: expected document\n%s\ngot\n%s\n", name,
            (const char*)named_string, (const char*)string);
    failures++;
  }

  tidy:
  raptor_free_serializer(serializer);
  if(named_serializer)
    raptor_free_serializer(named_serializer);
  if(string)
    raptor_free_memory(string);
  if(named_string)
    raptor_free_memory(named_string);

  return failures;
}

static int
test_default_parser(raptor_world *world, raptor_uri *base_uri)
{
  raptor_parser *parser;
  const char *name;
  const char *document = NULL;
  parse_result result = { 0, 0 };
  size_t i;
  int failures = 0;

  if(!raptor_world_get_parsers_count(world)) {
    fprintf(stderr, "Skipping the default parser: none are built\n");
    return 0;
  }

  parser = raptor_new_parser(world, NULL);
  if(!parser) {
    fprintf(stderr, "failed to create the default parser\n");
    return 1;
  }

  name = check_description("parser", raptor_parser_get_description(parser),
                           raptor_world_get_parser_description(world, 0));
  if(!name) {
    raptor_free_parser(parser);
    return 1;
  }
  if(!raptor_world_is_parser_name(world, name)) {
    fprintf(stderr, "default parser: name '%s' is not known\n", name);
    failures++;
  }

  for(i = 0; i < sizeof(documents) / sizeof(documents[0]); i++) {
    if(!strcmp(name, documents[i].name))
      document = documents[i].document;
  }

  raptor_parser_set_statement_handler(parser, &result, statement_handler);
  if(raptor_parser_parse_start(parser, base_uri)) {
    fprintf(stderr, "%s: failed to start a parse\n", name);
    failures++;
  } else if(!document) {
    fprintf(stderr, "%s: no document for this syntax, only started\n", name);
  } else if(raptor_parser_parse_chunk(parser, (const unsigned char*)document,
                                      strlen(document), 1) ||
            result.statements != 1 || result.unexpected) {
    fprintf(stderr, "%s: parse failed or gave wrong statements (%d, %d)\n",
            name, result.statements, result.unexpected);
    failures++;
  }
  raptor_free_parser(parser);

  return failures;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  raptor_uri *base_uri;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;
  base_uri = raptor_new_uri(world, (const unsigned char*)DOCUMENT_URI);
  if(!base_uri) {
    raptor_free_world(world);
    return 1;
  }

  failures += test_default_serializer(world, base_uri);
  failures += test_default_parser(world, base_uri);

  raptor_free_uri(base_uri);
  raptor_free_world(world);

  return failures;
}
