/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue116.c - Reusing an abbreviated RDF/XML serializer must not
 * emit subjects from an earlier document.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define FIRST_NS "http://example.org/first/"
#define SECOND_NS "http://example.org/second/"
#define KEEP_NS "http://example.org/keep/"

static int
bind_namespace(raptor_world *world, raptor_serializer *serializer,
               const char *uri, const char *prefix)
{
  raptor_uri *ns = raptor_new_uri(world, (const unsigned char*)uri);
  int rc;

  if(!ns)
    return 1;
  rc = raptor_serializer_set_namespace(serializer, ns,
                                       (const unsigned char*)prefix);
  raptor_free_uri(ns);
  return rc;
}

static int
write_statement(raptor_world *world, raptor_serializer *serializer,
                const char *uri, const char *predicate, const char *value)
{
  raptor_statement statement;
  int rc = 1;

  raptor_statement_init(&statement, world);
  if(uri)
    statement.subject = raptor_new_term_from_uri_string(
        world, (const unsigned char*)uri);
  else
    statement.subject = raptor_new_term_from_blank(
        world, (const unsigned char*)"b");
  statement.predicate = raptor_new_term_from_uri_string(
      world, (const unsigned char*)predicate);
  if(value)
    statement.object = raptor_new_term_from_literal(
        world, (const unsigned char*)value, NULL, NULL);
  else
    statement.object = raptor_new_term_from_blank(world, (const unsigned char*)"b");
  if(statement.subject && statement.predicate && statement.object)
    rc = raptor_serializer_serialize_statement(serializer, &statement);
  raptor_statement_clear(&statement);
  return rc;
}

static int
test_reuse(raptor_world *world, const char *syntax)
{
  raptor_serializer *serializer = raptor_new_serializer(world, syntax);
  void *first = NULL;
  void *second = NULL;
  int rc;

  if(!serializer)
    return 1;

  /* XMP writes empty rdf:about values, so identify subjects by literals. */
  rc = bind_namespace(world, serializer, KEEP_NS, "keep");
  if(!rc)
    rc = raptor_serializer_start_to_string(serializer, NULL, &first, NULL);
  if(!rc) {
    rc = write_statement(world, serializer, "http://example.org/one",
                         FIRST_NS "name", "first resource");
    /* In XMP the blank must belong to the packet's single resource. */
    if(!strcmp(syntax, "rdfxml-xmp"))
      rc |= write_statement(world, serializer, "http://example.org/one",
                            KEEP_NS "child", NULL);
    rc |= write_statement(world, serializer, NULL, KEEP_NS "name",
                          "first blank");
    rc |= raptor_serializer_serialize_end(serializer);
  }
  if(!rc)
    rc = raptor_serializer_start_to_string(serializer, NULL, &second, NULL);
  if(!rc) {
    rc = write_statement(world, serializer, "http://example.org/two",
                         SECOND_NS "name", "second resource");
    rc |= write_statement(world, serializer, "http://example.org/two",
                          KEEP_NS "name", "still bound");
    rc |= raptor_serializer_serialize_end(serializer);
  }
  /* A generated binding must not block a later explicit declaration. */
  if(!rc)
    rc = bind_namespace(world, serializer, FIRST_NS, "explicit");
  raptor_free_serializer(serializer);

  if(rc || !first || !second ||
     !strstr((const char*)first, FIRST_NS) ||
     !strstr((const char*)first, "<keep:name>first blank") ||
     strstr((const char*)second, FIRST_NS) ||
     !strstr((const char*)second, SECOND_NS) ||
     !strstr((const char*)second, "xmlns:keep=\"" KEEP_NS "\"") ||
     !strstr((const char*)second, "<keep:name>still bound") ||
     !strstr((const char*)first, "first resource") ||
     !strstr((const char*)second, "second resource") ||
     strstr((const char*)second, "first resource") ||
     strstr((const char*)second, "first blank")) {
    fprintf(stderr, "%s reuse failed\nFirst document:\n%s\nSecond document:\n%s\n",
            syntax, first ? (const char*)first : "(missing)",
            second ? (const char*)second : "(missing)");
    rc = 1;
  }
  if(first)
    raptor_free_memory(first);
  if(second)
    raptor_free_memory(second);
  return rc;
}

int
main(void)
{
  raptor_world *world = raptor_new_world();
  int failures;

  if(!world || raptor_world_open(world))
    return 1;
  failures = test_reuse(world, "rdfxml-abbrev");
  failures += test_reuse(world, "rdfxml-xmp");
  raptor_free_world(world);
  return failures;
}
