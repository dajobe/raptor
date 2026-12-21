/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue117.c - XMP packet syntax and repeated properties.
 */

#include <stdio.h>
#include <string.h>
#include "raptor2.h"

#define EX "http://example.org/"
#define DC "http://purl.org/dc/elements/1.1/"
#define RDF "http://www.w3.org/1999/02/22-rdf-syntax-ns#"
#define TYPE RDF "type"
#define U(s) ((const unsigned char*)(s))

static void
count_errors(void* data, raptor_log_message* message)
{
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR)
    (*(int*)data)++;
}

static int
add_from(raptor_world* world, raptor_serializer* serializer, const char* subject,
         const char* predicate, const char* value, const char* lang)
{
  raptor_statement st;
  int rc = 1;

  raptor_statement_init(&st, world);
  if(!strncmp(subject, "_:", 2))
    st.subject = raptor_new_term_from_blank(world, U(subject + 2));
  else
    st.subject = raptor_new_term_from_uri_string(world, U(subject));
  st.predicate = raptor_new_term_from_uri_string(world, U(predicate));
  if(!strncmp(value, "_:", 2))
    st.object = raptor_new_term_from_blank(world, U(value + 2));
  else if(!strcmp(predicate, TYPE) || !strcmp(predicate, EX "maker"))
    st.object = raptor_new_term_from_uri_string(world, U(value));
  else
    st.object = raptor_new_term_from_literal(world, U(value), NULL, U(lang));
  if(st.subject && st.predicate && st.object)
    rc = raptor_serializer_serialize_statement(serializer, &st);
  raptor_statement_clear(&st);
  return rc;
}

static int
check_abbrev(raptor_world* world, int* errors)
{
  raptor_serializer* s = raptor_new_serializer(world, "rdfxml-abbrev");
  void* buffer = NULL;
  int rc = 1;
  *errors = 0;
  if(s && !raptor_serializer_start_to_string(s, NULL, &buffer, NULL)) {
    rc = add_from(world, s, EX "a", EX "123", "bad predicate", NULL);
    rc |= add_from(world, s, EX "a", EX "p", "a-p", NULL);
    rc |= add_from(world, s, EX "b", TYPE, EX "123", NULL);
    rc |= add_from(world, s, EX "c", EX "p", "c-p", NULL);
    rc |= raptor_serializer_serialize_end(s);
    if(*errors != 2 || !buffer || !strstr((const char*)buffer, ">a-p<") ||
       !strstr((const char*)buffer, ">c-p<")) {
      fprintf(stderr, "Abbreviated RDF/XML did not recover from bad QNames\n");
      rc = 1;
    }
  }
  if(buffer)
    raptor_free_memory(buffer);
  if(s)
    raptor_free_serializer(s);
  return rc;
}

int
main(void)
{
  raptor_world* world = raptor_new_world();
  int errors = 0;
  int rc;

  if(!world || raptor_world_open(world))
    return 1;
  raptor_world_set_log_handler(world, &errors, count_errors);
  rc = check_abbrev(world, &errors);
  raptor_free_world(world);
  return rc;
}
