/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue150.c - Raptor test for GitHub issue 150
 * GraphViz DOT serializer leaks when freed without ending a document
 *
 * Each test stops at a different point in the life of a serializer and
 * then frees it.  Apart from the return codes and the documents that are
 * ended, nothing here can see a leak: a build with a leak checker such
 * as LeakSanitizer or valgrind fails the test if memory is leaked.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define EX_NS "http://example.org/ns#"

/* How far to take a document before the serializer is freed */
typedef enum {
  STOP_AFTER_CREATE,
  STOP_AFTER_NAMESPACE,
  STOP_AFTER_START,
  STOP_AFTER_STATEMENTS,
  STOP_AFTER_END
} stop_point;

typedef struct {
  const char *name;
  stop_point stop;
  int with_namespace;
  int with_statements;
  const char *document; /* expected, if the document is ended */
} test_case;

#define DOCUMENT_START \
  "digraph {\n\trankdir = LR;\n\tcharset=\"utf-8\";\n\n"

static const test_case test_cases[] = {
  { "created", STOP_AFTER_CREATE, 0, 0, NULL },
  { "namespace declared and not started", STOP_AFTER_NAMESPACE, 1, 0, NULL },
  { "started", STOP_AFTER_START, 0, 0, NULL },
  { "started with a namespace", STOP_AFTER_START, 1, 0, NULL },
  { "statements without end", STOP_AFTER_STATEMENTS, 0, 1, NULL },
  { "namespace and statements without end", STOP_AFTER_STATEMENTS, 1, 1,
    NULL },
  { "ended, empty", STOP_AFTER_END, 0, 0,
    DOCUMENT_START
    "\n\t// Resources\n"
    "\n\t// Anonymous nodes\n"
    "\n\t// Literals\n"
    "\n\tlabel=\"\\n\\nModel:\\n(Unknown)\";\n}\n" },
  { "ended, no namespace", STOP_AFTER_END, 0, 1,
    DOCUMENT_START
    "\t\"R" EX_NS "s\" -> \"B_:b\" [ label=\"" EX_NS "p\" ];\n"
    "\t\"B_:b\" -> \"Lvalue\" [ label=\"" EX_NS "p\" ];\n"
    "\n\t// Resources\n"
    "\t\"R" EX_NS "s\" [ label=\"" EX_NS "s\", shape = ellipse,"
    " color = blue ];\n"
    "\n\t// Anonymous nodes\n"
    "\t\"B_:b\" [ label=\"\", shape = circle, color = green ];\n"
    "\n\t// Literals\n"
    "\t\"Lvalue\" [ label=\"value\", shape = record ];\n"
    "\n\tlabel=\"\\n\\nModel:\\n(Unknown)\";\n}\n" },
  { "ended, with a namespace", STOP_AFTER_END, 1, 1,
    DOCUMENT_START
    "\t\"R" EX_NS "s\" -> \"B_:b\" [ label=\"ex:p\" ];\n"
    "\t\"B_:b\" -> \"Lvalue\" [ label=\"ex:p\" ];\n"
    "\n\t// Resources\n"
    "\t\"R" EX_NS "s\" [ label=\"ex:s\", shape = ellipse, color = blue ];\n"
    "\n\t// Anonymous nodes\n"
    "\t\"B_:b\" [ label=\"\", shape = circle, color = green ];\n"
    "\n\t// Literals\n"
    "\t\"Lvalue\" [ label=\"value\", shape = record ];\n"
    "\n\tlabel=\"\\n\\nModel:\\n(Unknown)\\n\\nNamespaces:\\n"
    "ex: " EX_NS "\\n\";\n}\n" }
};

static int
declare_namespace(raptor_world *world, raptor_serializer *serializer)
{
  raptor_uri *uri = raptor_new_uri(world, (const unsigned char*)EX_NS);
  int rc;

  if(!uri)
    return 1;
  rc = raptor_serializer_set_namespace(serializer, uri,
                                       (const unsigned char*)"ex");
  raptor_free_uri(uri);
  return rc;
}

/* Write two statements that between them use all three kinds of node */
static int
write_statements(raptor_world *world, raptor_serializer *serializer)
{
  raptor_statement statement;
  int i;
  int rc = 0;

  for(i = 0; !rc && i < 2; i++) {
    raptor_term *blank = raptor_new_term_from_blank(world,
                                                    (const unsigned char*)"b");

    raptor_statement_init(&statement, world);
    statement.predicate = raptor_new_term_from_uri_string(
        world, (const unsigned char*)EX_NS "p");
    if(!i) {
      statement.subject = raptor_new_term_from_uri_string(
          world, (const unsigned char*)EX_NS "s");
      statement.object = blank;
    } else {
      statement.subject = blank;
      statement.object = raptor_new_term_from_literal(
          world, (const unsigned char*)"value", NULL, NULL);
    }
    rc = !statement.subject || !statement.predicate || !statement.object ||
         raptor_serializer_serialize_statement(serializer, &statement);
    raptor_statement_clear(&statement);
  }
  return rc;
}

static int
run_test(raptor_world *world, const test_case *test, int to_iostream)
{
  raptor_serializer *serializer = raptor_new_serializer(world, "dot");
  raptor_iostream *iostr = NULL;
  void *document = NULL;
  int rc = !serializer;

  if(!rc && test->with_namespace)
    rc = declare_namespace(world, serializer);
  if(!rc && test->stop >= STOP_AFTER_START) {
    if(to_iostream) {
      iostr = raptor_new_iostream_to_string(world, &document, NULL, NULL);
      rc = !iostr ||
           raptor_serializer_start_to_iostream(serializer, NULL, iostr);
    } else
      rc = raptor_serializer_start_to_string(serializer, NULL, &document,
                                             NULL);
  }
  if(!rc && test->with_statements)
    rc = write_statements(world, serializer);
  if(!rc && test->stop >= STOP_AFTER_END)
    rc = raptor_serializer_serialize_end(serializer);

  if(serializer)
    raptor_free_serializer(serializer);
  if(iostr)
    raptor_free_iostream(iostr);

  if(!rc && test->document)
    rc = !document || strcmp((const char*)document, test->document);
  if(rc)
    fprintf(stderr, "%s (%s) failed, document:\n%s\n", test->name,
            to_iostream ? "iostream" : "string",
            document ? (const char*)document : "(missing)");
  if(document)
    raptor_free_memory(document);
  return rc;
}

static int
failing_write_byte(void *context, const int byte)
{
  (void)context;
  (void)byte;
  return 1;
}

static int
failing_write_bytes(void *context, const void *ptr, size_t size, size_t nmemb)
{
  (void)context;
  (void)ptr;
  (void)size;
  (void)nmemb;
  return -1;
}

static const raptor_iostream_handler failing_handler = {
  2, NULL, NULL, failing_write_byte, failing_write_bytes, NULL, NULL, NULL
};

/* A start fails when the header cannot be written */
static int
test_failed_start(raptor_world *world)
{
  raptor_serializer *serializer = raptor_new_serializer(world, "dot");
  raptor_iostream *iostr;
  int failed = 1;

  iostr = raptor_new_iostream_from_handler(world, NULL, &failing_handler);
  if(serializer && iostr && !declare_namespace(world, serializer))
    failed = !raptor_serializer_start_to_iostream(serializer, NULL, iostr);
  if(failed)
    fprintf(stderr, "A start to a failing iostream did not fail\n");

  if(serializer)
    raptor_free_serializer(serializer);
  if(iostr)
    raptor_free_iostream(iostr);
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

  if(!raptor_world_is_serializer_name(world, "dot"))
    fprintf(stderr, "Skipping: the dot serializer is not built\n");
  else {
    for(i = 0; i < sizeof(test_cases) / sizeof(test_cases[0]); i++) {
      failures += run_test(world, &test_cases[i], 0);
      if(test_cases[i].stop >= STOP_AFTER_START)
        failures += run_test(world, &test_cases[i], 1);
    }
    failures += test_failed_start(world);
  }

  raptor_free_world(world);

  return failures;
}
