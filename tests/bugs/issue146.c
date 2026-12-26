/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue146.c - Raptor test for GitHub issue 146
 * Reusing a dot or JSON serializer writes a wrong second document
 *
 * A serializer can be started more than once.  Each document must hold
 * its own statements only and be the same as a new serializer writes,
 * whether the document before it ended, was abandoned or failed while it
 * was being written.  Namespaces that the application declared belong to
 * the serializer and stay for the documents after.
 *
 * The other serializers get the same checks.  Any that is not built is
 * skipped.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define EX_NS "http://example.org/ns#"

/* Terms: "_:x" is a blank node, "'x" is a literal, others are URIs */
typedef struct {
  const char *subject;
  const char *predicate;
  const char *object;
} triple;

/* Two objects for a predicate, two predicates for a subject and more
 * than one subject, for each of the commas that JSON writes */
static const triple first_triples[] = {
  { EX_NS "s1", EX_NS "p1", "'first literal" },
  { EX_NS "s1", EX_NS "p1", "'shared literal" },
  { EX_NS "s1", EX_NS "p2", EX_NS "shared" },
  { EX_NS "shared", EX_NS "p1", "_:shared" },
  { "_:first", EX_NS "p1", EX_NS "o1" },
  { "_:shared", EX_NS "p1", "'first literal" },
  { NULL, NULL, NULL }
};

static const triple second_triples[] = {
  { EX_NS "s2", EX_NS "p1", "'second literal" },
  { EX_NS "s2", EX_NS "p1", "'shared literal" },
  { EX_NS "s2", EX_NS "p3", EX_NS "shared" },
  { EX_NS "shared", EX_NS "p1", "_:shared" },
  { "_:second", EX_NS "p1", EX_NS "o2" },
  { "_:shared", EX_NS "p1", "'second literal" },
  { NULL, NULL, NULL }
};

static const char * const serializer_names[] = {
  "dot", "json", "json-triples", "ntriples", "nquads", "html", "turtle",
  "mkr", "rdfxml", "rdfxml-abbrev"
};

typedef struct {
  void *string;
  size_t length;
} text;

typedef struct {
  raptor_world *world;
  raptor_uri *base_uri;
  const char *name;
  /* what a new serializer writes, without and with a namespace declared */
  text first;
  text second;
  text second_namespace;
} test_state;

static void
free_text(text *t)
{
  if(t->string)
    raptor_free_memory(t->string);
  t->string = NULL;
  t->length = 0;
}

static raptor_term*
make_term(raptor_world *world, const char *value)
{
  if(!strncmp(value, "_:", 2))
    return raptor_new_term_from_blank(world, (const unsigned char*)value + 2);
  if(*value == '\'')
    return raptor_new_term_from_literal(world, (const unsigned char*)value + 1,
                                        NULL, NULL);
  return raptor_new_term_from_uri_string(world, (const unsigned char*)value);
}

static int
write_triples(raptor_world *world, raptor_serializer *serializer,
              const triple *triples)
{
  int rc = 0;

  for( ; !rc && triples->subject; triples++) {
    raptor_statement statement;

    raptor_statement_init(&statement, world);
    statement.subject = make_term(world, triples->subject);
    statement.predicate = make_term(world, triples->predicate);
    statement.object = make_term(world, triples->object);
    rc = !statement.subject || !statement.predicate || !statement.object ||
         raptor_serializer_serialize_statement(serializer, &statement);
    raptor_statement_clear(&statement);
  }
  return rc;
}

static int
declare_namespace(test_state *state, raptor_serializer *serializer)
{
  raptor_uri *uri = raptor_new_uri(state->world, (const unsigned char*)EX_NS);
  int rc;

  if(!uri)
    return 1;
  rc = raptor_serializer_set_namespace(serializer, uri,
                                       (const unsigned char*)"ex");
  raptor_free_uri(uri);
  return rc;
}

static int
write_document(test_state *state, raptor_serializer *serializer,
               const triple *triples, text *result)
{
  return raptor_serializer_start_to_string(serializer, state->base_uri,
                                           &result->string,
                                           &result->length) ||
         write_triples(state->world, serializer, triples) ||
         raptor_serializer_serialize_end(serializer) || !result->string;
}

/* Write a document with a used serializer and compare it */
static int
check_document(test_state *state, raptor_serializer *serializer,
               const triple *triples, const text *expected, const char *what)
{
  text result = { NULL, 0 };
  int failed;

  failed = write_document(state, serializer, triples, &result) ||
           result.length != expected->length ||
           memcmp(result.string, expected->string, result.length);
  if(failed)
    fprintf(stderr, "%s: %s: expected document\n%s\ngot\n%s\n", state->name,
            what, (const char*)expected->string,
            result.string ? (const char*)result.string : "(missing)");
  free_text(&result);
  return failed;
}

/* Learn what a new serializer writes */
static int
new_document(test_state *state, const triple *triples, int with_namespace,
             text *result)
{
  raptor_serializer *serializer = raptor_new_serializer(state->world,
                                                        state->name);
  int failed;

  failed = !serializer ||
           (with_namespace && declare_namespace(state, serializer)) ||
           write_document(state, serializer, triples, result);
  if(failed)
    fprintf(stderr, "%s: a new serializer failed\n", state->name);
  if(serializer)
    raptor_free_serializer(serializer);
  return failed;
}

/* Three documents that all end */
static int
test_ended(test_state *state)
{
  raptor_serializer *serializer = raptor_new_serializer(state->world,
                                                        state->name);
  int failures;

  if(!serializer)
    return 1;
  failures = check_document(state, serializer, first_triples, &state->first,
                            "document 1 of 3");
  failures += check_document(state, serializer, second_triples,
                             &state->second, "document 2 of 3");
  failures += check_document(state, serializer, first_triples, &state->first,
                             "document 3 of 3");
  raptor_free_serializer(serializer);
  return failures;
}

/* A document that was started, perhaps given statements, and not ended */
static int
test_abandoned(test_state *state, const triple *triples, const char *what)
{
  raptor_serializer *serializer = raptor_new_serializer(state->world,
                                                        state->name);
  text abandoned = { NULL, 0 };
  int failures = 1;

  if(serializer &&
     !raptor_serializer_start_to_string(serializer, state->base_uri,
                                        &abandoned.string,
                                        &abandoned.length) &&
     !(triples && write_triples(state->world, serializer, triples)))
    failures = check_document(state, serializer, second_triples,
                              &state->second, what);
  else
    fprintf(stderr, "%s: %s: could not write the first document\n",
            state->name, what);

  if(serializer)
    raptor_free_serializer(serializer);
  free_text(&abandoned);
  return failures;
}

/* An iostream that fails after a number of writes */
static int
limited_write_byte(void *context, const int byte)
{
  int *remaining = (int*)context;

  (void)byte;
  if(!*remaining)
    return 1;
  (*remaining)--;
  return 0;
}

static int
limited_write_bytes(void *context, const void *ptr, size_t size, size_t nmemb)
{
  int *remaining = (int*)context;

  (void)ptr;
  (void)size;
  if(!*remaining)
    return -1;
  (*remaining)--;
  return (int)nmemb;
}

static const raptor_iostream_handler limited_handler = {
  2, NULL, NULL, limited_write_byte, limited_write_bytes, NULL, NULL, NULL
};

/* Fail the first document at each of its writes in turn: in the start,
 * in a statement or in the end, whichever the serializer writes in */
static int
test_write_failures(test_state *state)
{
  int limit;
  int failures = 0;
  int first_failed = 1;

  for(limit = 0; first_failed && !failures; limit++) {
    int remaining = limit;
    raptor_serializer *serializer = raptor_new_serializer(state->world,
                                                          state->name);
    raptor_iostream *iostr;

    iostr = raptor_new_iostream_from_handler(state->world, &remaining,
                                             &limited_handler);
    if(!serializer || !iostr)
      failures = 1;
    else {
      first_failed =
        raptor_serializer_start_to_iostream(serializer, state->base_uri,
                                            iostr) ||
        write_triples(state->world, serializer, first_triples) ||
        raptor_serializer_serialize_end(serializer);
      if(!limit && !first_failed) {
        fprintf(stderr, "%s: failed writes were not reported\n", state->name);
        failures++;
      }
      failures += check_document(state, serializer, second_triples,
                                 &state->second, "after a failed write");
      if(failures)
        fprintf(stderr, "%s: failed after %d writes\n", state->name, limit);
    }
    if(serializer)
      raptor_free_serializer(serializer);
    if(iostr)
      raptor_free_iostream(iostr);
  }
  return failures;
}

/* A namespace declared before the first document or during it stays */
static int
test_namespace(test_state *state, int during)
{
  raptor_serializer *serializer = raptor_new_serializer(state->world,
                                                        state->name);
  text first = { NULL, 0 };
  int failures = 1;

  if(serializer &&
     (during || !declare_namespace(state, serializer)) &&
     !raptor_serializer_start_to_string(serializer, state->base_uri,
                                        &first.string, &first.length) &&
     (!during || !declare_namespace(state, serializer)) &&
     !write_triples(state->world, serializer, first_triples) &&
     !raptor_serializer_serialize_end(serializer))
    failures = check_document(state, serializer, second_triples,
                              &state->second_namespace,
                              during ? "namespace declared during document 1" :
                              "namespace declared before document 1");
  else
    fprintf(stderr, "%s: could not write a document with a namespace\n",
            state->name);

  if(serializer)
    raptor_free_serializer(serializer);
  free_text(&first);
  return failures;
}

static int
count_string(const text *t, const char *find)
{
  const char *p = (const char*)t->string;
  int count = 0;

  while((p = strstr(p, find))) {
    count++;
    p++;
  }
  return count;
}

static void
count_errors(void *data, raptor_log_message *message)
{
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR)
    (*(int*)data)++;
}

/* Redland serializes to a caller-owned string stream and stops on the
 * first failed statement.  Unrepresentable triples must not prevent
 * later ones from being written, or leave an open element behind. */
static int
test_rdfxml_recovery(test_state *state)
{
  static const triple mixed[] = {
    { EX_NS "s", EX_NS "p", "'before" },
    { EX_NS "bad\xfc", EX_NS "p", "'omitted" },
    { EX_NS "s", "http://bad.example.org/", "'omitted" },
    { EX_NS "s", EX_NS "p", "'omitted\xfc" },
    { EX_NS "s", EX_NS "p", EX_NS "bad\xc2x" },
    { EX_NS "s", EX_NS "p", "'after" },
    { NULL, NULL, NULL }
  };
  raptor_world *world = state->world;
  raptor_serializer *serializer = raptor_new_serializer(world, state->name);
  text result = { NULL, 0 };
  raptor_iostream *io = raptor_new_iostream_to_string(world, &result.string,
                                                       &result.length, NULL);
  int errors = 0;
  int failed;

  raptor_world_set_log_handler(world, &errors, count_errors);
  failed = !serializer || !io ||
           raptor_serializer_start_to_iostream(serializer, state->base_uri, io) ||
           write_triples(world, serializer, mixed) ||
           raptor_serializer_serialize_end(serializer);
  raptor_world_set_log_handler(world, NULL, NULL);
  if(io)
    raptor_free_iostream(io);
  if(failed || !result.string || errors != 4 ||
     count_string(&result, "<rdf:Description") != 2 ||
     count_string(&result, "</rdf:Description>") != 2 ||
     count_string(&result, "<!-- Skipped RDF statement") != 4 ||
     count_string(&result, "omitted") || count_string(&result, "bad") ||
     !count_string(&result, ">before<") || !count_string(&result, ">after<") ||
     !count_string(&result, "</rdf:RDF>")) {
    fprintf(stderr, "rdfxml: recovery failed with %d errors\n%s\n", errors,
            result.string ? (const char*)result.string : "(missing)");
    failed = 1;
  } else {
    failed = check_document(state, serializer, second_triples,
                            &state->second, "after skipped statements");
  }
  if(serializer)
    raptor_free_serializer(serializer);
  free_text(&result);
  return failed;
}

/* The documents that the others are compared with hold their own
 * statements, so that two documents with none are not taken as equal */
static int
check_references(test_state *state)
{
  if(count_string(&state->first, "first literal") &&
     !count_string(&state->first, "second literal") &&
     count_string(&state->second, "second literal") &&
     !count_string(&state->second, "first literal"))
    return 0;
  fprintf(stderr, "%s: a new serializer wrote unexpected documents\n%s\nand\n%s\n",
          state->name, (const char*)state->first.string,
          (const char*)state->second.string);
  return 1;
}

/* The documents that the dot serializer is compared with have each node
 * once in the node lists and nothing of the other document */
static int
check_dot_nodes(test_state *state)
{
  if(count_string(&state->second, "\t\"R" EX_NS "shared\" [") == 1 &&
     count_string(&state->second, "\t\"B_:shared\" [") == 1 &&
     count_string(&state->second, "\t\"Lshared literal\" [") == 1 &&
     !count_string(&state->second, "first") &&
     !count_string(&state->second, EX_NS "s1") &&
     !count_string(&state->second, "Namespaces:") &&
     count_string(&state->second_namespace, "\\nex: " EX_NS "\\n") == 1)
    return 0;
  fprintf(stderr, "dot: unexpected nodes or namespaces in\n%s\nor\n%s\n",
          (const char*)state->second.string,
          (const char*)state->second_namespace.string);
  return 1;
}

static int
test_serializer(raptor_world *world, raptor_uri *base_uri, const char *name)
{
  test_state state;
  int has_namespaces = !strcmp(name, "dot") || !strcmp(name, "turtle") ||
                       !strcmp(name, "mkr") || !strcmp(name, "rdfxml") ||
                       !strcmp(name, "rdfxml-abbrev");
  int failures;

  memset(&state, '\0', sizeof(state));
  state.world = world;
  state.base_uri = base_uri;
  state.name = name;

  failures = new_document(&state, first_triples, 0, &state.first) ||
             new_document(&state, second_triples, 0, &state.second) ||
             (has_namespaces &&
              new_document(&state, second_triples, 1,
                           &state.second_namespace));
  if(!failures)
    failures = check_references(&state);
  if(!failures) {
    failures += test_ended(&state);
    failures += test_abandoned(&state, NULL, "after a start only");
    failures += test_abandoned(&state, first_triples,
                               "after statements and no end");
    failures += test_write_failures(&state);
    if(has_namespaces) {
      failures += test_namespace(&state, 0);
      failures += test_namespace(&state, 1);
    }
    if(!strcmp(name, "dot"))
      failures += check_dot_nodes(&state);
    if(!strcmp(name, "rdfxml"))
      failures += test_rdfxml_recovery(&state);
  }

  free_text(&state.first);
  free_text(&state.second);
  free_text(&state.second_namespace);
  return failures;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  raptor_uri *base_uri;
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

  for(i = 0; i < sizeof(serializer_names) / sizeof(serializer_names[0]); i++) {
    if(raptor_world_is_serializer_name(world, serializer_names[i]))
      failures += test_serializer(world, base_uri, serializer_names[i]);
    else
      fprintf(stderr, "Skipping %s: the serializer is not built\n",
              serializer_names[i]);
  }

  raptor_free_uri(base_uri);
  raptor_free_world(world);

  return failures;
}
