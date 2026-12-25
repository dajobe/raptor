/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue159.c - Raptor test for GitHub issue 159
 * GraphViz DOT serializer output depends on when a namespace is declared
 *
 * A namespace can be declared before, between or after the statements
 * of a document.  The document must be the same in each case: one node
 * for each term, and every label shortened with the namespaces of the
 * whole document.
 *
 * The labels are checked too.  A label uses the namespace that shortens
 * it the most, marks the default namespace with a colon, is the full URI
 * for a namespace URI itself, and escapes what graphviz would otherwise
 * read as syntax.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define EG "http://example.org/"
#define EX_NS EG "ns#"
#define A_NS EG "a#"
#define DT_NS EG "types#"
#define DEFAULT_NS EG "default#"

#define DOCUMENT_START \
  "digraph {\n\trankdir = LR;\n\tcharset=\"utf-8\";\n\n"
#define RESOURCES "\n\t// Resources\n"
#define BLANKS "\n\t// Anonymous nodes\n"
#define LITERALS "\n\t// Literals\n"
#define RESOURCE_END ", shape = ellipse, color = blue ];\n"
#define BLANK_END " [ label=\"\", shape = circle, color = green ];\n"
#define LITERAL_END ", shape = record ];\n"
#define LEGEND "\n\tlabel=\"\\n\\nModel:\\n"
#define NAMESPACES "\\n\\nNamespaces:\\n"
#define DOCUMENT_END "\";\n}\n"

#define MAX_STEPS 8
#define MAX_EXPECTED 12

/* A step declares a namespace if prefix is set, where "" is the default
 * namespace, and otherwise writes a statement.  Terms: "_:x" is a blank
 * node, "'x" is a literal, others are URIs. */
typedef struct {
  const char *prefix;
  const char *subject; /* or the namespace URI */
  const char *predicate;
  const char *object;
  const char *datatype;
  const char *language;
  int rc; /* expected from a declaration */
} step;

typedef struct {
  const char *name;
  const char *base; /* base URI or NULL */
  step steps[MAX_STEPS];
  int edges;
  int nodes;
  const char *expected[MAX_EXPECTED]; /* each found once */
} test_case;


/* The statements and the namespaces that are written in every order.
 * Each namespace is used by a subject, an object, a predicate or a
 * datatype in more than one statement. */
static const step order_statements[] = {
  { NULL, EX_NS "s", A_NS "p", "'one", NULL, NULL, 0 },
  { NULL, EX_NS "s", EX_NS "q", "_:b", NULL, NULL, 0 },
  { NULL, "_:b", EX_NS "q", EX_NS "s", NULL, NULL, 0 },
  { NULL, EX_NS "s", EX_NS "q", "'two", NULL, NULL, 0 },
  { NULL, "_:b", A_NS "p", "'5", DT_NS "size", NULL, 0 },
  { NULL, EX_NS "o", A_NS "p", "'5", DT_NS "size", NULL, 0 }
};
#define ORDER_STATEMENTS 6

static const step order_namespaces[] = {
  { "ex", EX_NS, NULL, NULL, NULL, NULL, 0 },
  { "a", A_NS, NULL, NULL, NULL, NULL, 0 },
  { "dt", DT_NS, NULL, NULL, NULL, NULL, 0 }
};
#define ORDER_NAMESPACES 3

/* All of the document but the list of namespaces, which is in the order
 * of declaration */
static const char order_body[] =
  DOCUMENT_START
  "\t\"R" EX_NS "s\" -> \"Lone\" [ label=\"a:p\" ];\n"
  "\t\"R" EX_NS "s\" -> \"B_:b\" [ label=\"ex:q\" ];\n"
  "\t\"B_:b\" -> \"R" EX_NS "s\" [ label=\"ex:q\" ];\n"
  "\t\"R" EX_NS "s\" -> \"Ltwo\" [ label=\"ex:q\" ];\n"
  "\t\"B_:b\" -> \"L5|Datatype: " DT_NS "size\" [ label=\"a:p\" ];\n"
  "\t\"R" EX_NS "o\" -> \"L5|Datatype: " DT_NS "size\" [ label=\"a:p\" ];\n"
  RESOURCES
  "\t\"R" EX_NS "s\" [ label=\"ex:s\"" RESOURCE_END
  "\t\"R" EX_NS "o\" [ label=\"ex:o\"" RESOURCE_END
  BLANKS
  "\t\"B_:b\"" BLANK_END
  LITERALS
  "\t\"Lone\" [ label=\"one\"" LITERAL_END
  "\t\"Ltwo\" [ label=\"two\"" LITERAL_END
  "\t\"L5|Datatype: " DT_NS "size\" [ label=\"5|Datatype: dt:size\""
  LITERAL_END
  LEGEND "(Unknown)" NAMESPACES;

static const char order_legend[] =
  "ex: " EX_NS "\\n" "a: " A_NS "\\n" "dt: " DT_NS "\\n" DOCUMENT_END;

static const char order_legend_reversed[] =
  "dt: " DT_NS "\\n" "a: " A_NS "\\n" "ex: " EX_NS "\\n" DOCUMENT_END;


static const test_case test_cases[] = {
  { "longest namespace, declared last", NULL,
    {
      { "a", EG, NULL, NULL, NULL, NULL, 0 },
      { "b", EG "b#", NULL, NULL, NULL, NULL, 0 },
      { NULL, EG "b#s", EG "b#p", EG "x", NULL, NULL, 0 },
      { NULL, EG "x", EG "y", "'5", EG "b#t", NULL, 0 }
    },
    2, 3,
    {
      "\t\"R" EG "b#s\" -> \"R" EG "x\" [ label=\"b:p\" ];\n",
      "\t\"R" EG "x\" -> \"L5|Datatype: " EG "b#t\" [ label=\"a:y\" ];\n",
      "\t\"R" EG "b#s\" [ label=\"b:s\"" RESOURCE_END,
      "\t\"R" EG "x\" [ label=\"a:x\"" RESOURCE_END,
      "\t\"L5|Datatype: " EG "b#t\" [ label=\"5|Datatype: b:t\"" LITERAL_END,
      NAMESPACES "a: " EG "\\n" "b: " EG "b#\\n" DOCUMENT_END
    }
  },
  { "longest namespace, declared first", NULL,
    {
      { NULL, EG "b#s", EG "b#p", EG "x", NULL, NULL, 0 },
      { "b", EG "b#", NULL, NULL, NULL, NULL, 0 },
      { NULL, EG "x", EG "y", "'5", EG "b#t", NULL, 0 },
      { "a", EG, NULL, NULL, NULL, NULL, 0 }
    },
    2, 3,
    {
      "\t\"R" EG "b#s\" -> \"R" EG "x\" [ label=\"b:p\" ];\n",
      "\t\"R" EG "x\" -> \"L5|Datatype: " EG "b#t\" [ label=\"a:y\" ];\n",
      "\t\"R" EG "b#s\" [ label=\"b:s\"" RESOURCE_END,
      "\t\"R" EG "x\" [ label=\"a:x\"" RESOURCE_END,
      "\t\"L5|Datatype: " EG "b#t\" [ label=\"5|Datatype: b:t\"" LITERAL_END,
      NAMESPACES "b: " EG "b#\\n" "a: " EG "\\n" DOCUMENT_END
    }
  },
  { "default namespace", NULL,
    {
      { NULL, DEFAULT_NS "s", DEFAULT_NS "p", EX_NS "o", NULL, NULL, 0 },
      { "", DEFAULT_NS, NULL, NULL, NULL, NULL, 0 },
      { "ex", EX_NS, NULL, NULL, NULL, NULL, 0 },
      { NULL, EX_NS "o", EX_NS "q", "'5", DEFAULT_NS "t", NULL, 0 }
    },
    2, 3,
    {
      "\t\"R" DEFAULT_NS "s\" -> \"R" EX_NS "o\" [ label=\":p\" ];\n",
      "\t\"R" DEFAULT_NS "s\" [ label=\":s\"" RESOURCE_END,
      "\t\"R" EX_NS "o\" [ label=\"ex:o\"" RESOURCE_END,
      "\t\"L5|Datatype: " DEFAULT_NS "t\" [ label=\"5|Datatype: :t\""
      LITERAL_END,
      NAMESPACES ": " DEFAULT_NS "\\n" "ex: " EX_NS "\\n" DOCUMENT_END
    }
  },
  { "URI that is a namespace URI", NULL,
    {
      { "ex", EX_NS, NULL, NULL, NULL, NULL, 0 },
      { "", DEFAULT_NS, NULL, NULL, NULL, NULL, 0 },
      { NULL, EX_NS, EX_NS "p", DEFAULT_NS, NULL, NULL, 0 },
      { NULL, DEFAULT_NS, DEFAULT_NS, "'5", EX_NS, NULL, 0 }
    },
    2, 3,
    {
      "\t\"R" EX_NS "\" -> \"R" DEFAULT_NS "\" [ label=\"ex:p\" ];\n",
      "\t\"R" DEFAULT_NS "\" -> \"L5|Datatype: " EX_NS "\""
      " [ label=\"" DEFAULT_NS "\" ];\n",
      "\t\"R" EX_NS "\" [ label=\"" EX_NS "\"" RESOURCE_END,
      "\t\"R" DEFAULT_NS "\" [ label=\"" DEFAULT_NS "\"" RESOURCE_END,
      "\t\"L5|Datatype: " EX_NS "\" [ label=\"5|Datatype: " EX_NS "\""
      LITERAL_END
    }
  },
  /* A quote and a backslash are escaped everywhere.  The characters that
   * divide a record are escaped in a literal, which is drawn as one. */
  { "characters that are graphviz syntax", EG "base\"x\\y",
    {
      { "ex", EX_NS, NULL, NULL, NULL, NULL, 0 },
      { "q", EG "q\"#", NULL, NULL, NULL, NULL, 0 },
      { NULL, EG "a\"b\\c|d{e}<f>", EX_NS "p\"q\\r", "_:b\"c", NULL, NULL,
        0 },
      { NULL, "_:b\"c", EX_NS "p", "'x\"y\\z|{w}<v>\nu", NULL, "en", 0 },
      { NULL, "_:b\"c", EX_NS "p", "'<b>5</b>", EX_NS "t|u\"v", NULL, 0 }
    },
    3, 4,
    {
      "\t\"R" EG "a\\\"b\\\\c|d{e}<f>\" -> \"B_:b\\\"c\""
      " [ label=\"ex:p\\\"q\\\\r\" ];\n",
      "\t\"B_:b\\\"c\" -> \"Lx\\\"y\\\\z\\|\\{w\\}\\<v\\>\\nu|Language: en\""
      " [ label=\"ex:p\" ];\n",
      "\t\"B_:b\\\"c\" -> \"L\\<b\\>5\\</b\\>|Datatype: " EX_NS "t\\|u\\\"v\""
      " [ label=\"ex:p\" ];\n",
      "\t\"R" EG "a\\\"b\\\\c|d{e}<f>\""
      " [ label=\"" EG "a\\\"b\\\\c|d{e}<f>\"" RESOURCE_END,
      "\t\"B_:b\\\"c\"" BLANK_END,
      "\t\"Lx\\\"y\\\\z\\|\\{w\\}\\<v\\>\\nu|Language: en\""
      " [ label=\"x\\\"y\\\\z\\|\\{w\\}\\<v\\>\\nu|Language: en\""
      LITERAL_END,
      "\t\"L\\<b\\>5\\</b\\>|Datatype: " EX_NS "t\\|u\\\"v\""
      " [ label=\"\\<b\\>5\\</b\\>|Datatype: ex:t\\|u\\\"v\"" LITERAL_END,
      LEGEND EG "base\\\"x\\\\y" NAMESPACES "ex: " EX_NS "\\n"
      "q: " EG "q\\\"#\\n" DOCUMENT_END
    }
  },
  /* A language tag is kept in lower case, so these are one literal with
   * one node */
  { "literals with one language spelled twice", NULL,
    {
      { NULL, "_:b", EX_NS "p", "'chat", NULL, "fr", 0 },
      { NULL, "_:c", EX_NS "p", "'chat", NULL, "FR", 0 }
    },
    2, 3,
    {
      "\t\"B_:b\" -> \"Lchat|Language: fr\" [ label=\"" EX_NS "p\" ];\n",
      "\t\"B_:c\" -> \"Lchat|Language: fr\" [ label=\"" EX_NS "p\" ];\n",
      "\t\"Lchat|Language: fr\" [ label=\"chat|Language: fr\"" LITERAL_END
    }
  },
  /* The first use of a prefix stays, so that the list of namespaces
   * explains every label.  URIs of the second namespace are in full. */
  { "prefix declared twice", NULL,
    {
      { "ex", EX_NS, NULL, NULL, NULL, NULL, 0 },
      { NULL, EX_NS "s", A_NS "p", A_NS "o", NULL, NULL, 0 },
      { "ex", A_NS, NULL, NULL, NULL, NULL, 1 }
    },
    1, 2,
    {
      "\t\"R" EX_NS "s\" -> \"R" A_NS "o\" [ label=\"" A_NS "p\" ];\n",
      "\t\"R" EX_NS "s\" [ label=\"ex:s\"" RESOURCE_END,
      "\t\"R" A_NS "o\" [ label=\"" A_NS "o\"" RESOURCE_END,
      NAMESPACES "ex: " EX_NS "\\n" DOCUMENT_END
    }
  },
  { "namespace declared twice", NULL,
    {
      { NULL, EX_NS "s", EX_NS "p", EX_NS "o", NULL, NULL, 0 },
      { "ex", EX_NS, NULL, NULL, NULL, NULL, 0 },
      { "other", EX_NS, NULL, NULL, NULL, NULL, 1 }
    },
    1, 2,
    {
      "\t\"R" EX_NS "s\" -> \"R" EX_NS "o\" [ label=\"ex:p\" ];\n",
      "\t\"R" EX_NS "s\" [ label=\"ex:s\"" RESOURCE_END,
      "\t\"R" EX_NS "o\" [ label=\"ex:o\"" RESOURCE_END,
      NAMESPACES "ex: " EX_NS "\\n" DOCUMENT_END
    }
  }
};


/* Namespaces are declared on the elements that use them, which is after
 * the parser has reported statements that use the same URIs */
static const char rdfxml_content[] =
  "<?xml version=\"1.0\"?>\n"
  "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
  "  <rdf:Description rdf:about=\"" EX_NS "s\">\n"
  "    <a:p xmlns:a=\"" A_NS "\">one</a:p>\n"
  "    <ex:q xmlns:ex=\"" EX_NS "\" rdf:resource=\"" DEFAULT_NS "o\"/>\n"
  "  </rdf:Description>\n"
  "  <rdf:Description rdf:about=\"" DEFAULT_NS "o\">\n"
  "    <p xmlns=\"" DEFAULT_NS "\" rdf:datatype=\"" DT_NS "size\">5</p>\n"
  "    <dt:size xmlns:dt=\"" DT_NS "\" rdf:resource=\"" EX_NS "s\"/>\n"
  "  </rdf:Description>\n"
  "</rdf:RDF>\n";

static const char rdfxml_document[] =
  DOCUMENT_START
  "\t\"R" EX_NS "s\" -> \"Lone\" [ label=\"a:p\" ];\n"
  "\t\"R" EX_NS "s\" -> \"R" DEFAULT_NS "o\" [ label=\"ex:q\" ];\n"
  "\t\"R" DEFAULT_NS "o\" -> \"L5|Datatype: " DT_NS "size\""
  " [ label=\":p\" ];\n"
  "\t\"R" DEFAULT_NS "o\" -> \"R" EX_NS "s\" [ label=\"dt:size\" ];\n"
  RESOURCES
  "\t\"R" EX_NS "s\" [ label=\"ex:s\"" RESOURCE_END
  "\t\"R" DEFAULT_NS "o\" [ label=\":o\"" RESOURCE_END
  BLANKS
  LITERALS
  "\t\"Lone\" [ label=\"one\"" LITERAL_END
  "\t\"L5|Datatype: " DT_NS "size\" [ label=\"5|Datatype: dt:size\""
  LITERAL_END
  LEGEND EG NAMESPACES
  "rdf: http://www.w3.org/1999/02/22-rdf-syntax-ns#\\n"
  "a: " A_NS "\\n" "ex: " EX_NS "\\n" ": " DEFAULT_NS "\\n"
  "dt: " DT_NS "\\n" DOCUMENT_END;


/* A second document on the serializer of the first.  The namespace of
 * the first document is kept and its statements are not. */
static const step first_steps[] = {
  { NULL, EX_NS "s", EX_NS "q", "'one", NULL, NULL, 0 },
  { "ex", EX_NS, NULL, NULL, NULL, NULL, 0 }
};

static const char first_document[] =
  DOCUMENT_START
  "\t\"R" EX_NS "s\" -> \"Lone\" [ label=\"ex:q\" ];\n"
  RESOURCES
  "\t\"R" EX_NS "s\" [ label=\"ex:s\"" RESOURCE_END
  BLANKS
  LITERALS
  "\t\"Lone\" [ label=\"one\"" LITERAL_END
  LEGEND "(Unknown)" NAMESPACES "ex: " EX_NS "\\n" DOCUMENT_END;

static const step second_steps[] = {
  { NULL, A_NS "x", EX_NS "q", "_:b", NULL, NULL, 0 },
  { "a", A_NS, NULL, NULL, NULL, NULL, 0 }
};

static const char second_document[] =
  DOCUMENT_START
  "\t\"R" A_NS "x\" -> \"B_:b\" [ label=\"ex:q\" ];\n"
  RESOURCES
  "\t\"R" A_NS "x\" [ label=\"a:x\"" RESOURCE_END
  BLANKS
  "\t\"B_:b\"" BLANK_END
  LITERALS
  LEGEND "(Unknown)" NAMESPACES "ex: " EX_NS "\\n" "a: " A_NS "\\n"
  DOCUMENT_END;


typedef struct {
  raptor_serializer *serializer;
  int failures;
} parse_state;


static void
issue159_log_handler(void *user_data, raptor_log_message *message)
{
  if(message->level >= RAPTOR_LOG_LEVEL_WARN)
    (*(int*)user_data)++;
}


static int
count_string(const char *string, const char *find)
{
  int count = 0;

  while((string = strstr(string, find))) {
    count++;
    string++;
  }
  return count;
}


/* Return the end of the double quoted string that starts at s, or NULL.
 * A backslash escapes the character after it. */
static const char*
quoted_end(const char *s)
{
  if(*s != '"')
    return NULL;
  for(s++; *s && *s != '"'; s++) {
    if(*s == '\\' && s[1])
      s++;
  }
  return *s ? s + 1 : NULL;
}


/* Count the node definitions for a quoted identifier */
static int
count_definitions(const char *document, const char *id, size_t id_len)
{
  static const char label[] = " [ label=\"";
  const char *line;
  int count = 0;

  for(line = strstr(document, "\n\t\""); line;
      line = strstr(line + 1, "\n\t\"")) {
    if(!strncmp(line + 2, id, id_len) &&
       !strncmp(line + 2 + id_len, label, sizeof(label) - 1))
      count++;
  }
  return count;
}


/* Check that the edges and the node definitions are well formed, that
 * each identifier an edge uses has one definition and that there are as
 * many of each as expected */
static int
check_structure(const char *name, const char *document, int expected_edges,
                int expected_nodes)
{
  static const char arrow[] = " -> ";
  static const char label[] = " [ label=";
  const char *line;
  int edges = 0;
  int nodes = 0;
  int failures = 0;

  /* Edges and definitions are the lines that start with a tab and a
   * double quote */
  for(line = strstr(document, "\n\t\""); line;
      line = strstr(line, "\n\t\"")) {
    const char *ids[2];
    const char *end;
    int n = 0;
    int i;

    line += 2;
    ids[n++] = line;
    end = quoted_end(line);
    if(end && !strncmp(end, arrow, sizeof(arrow) - 1)) {
      ids[n++] = end + sizeof(arrow) - 1;
      end = quoted_end(ids[1]);
      edges++;
    } else
      nodes++;

    /* then a label, the rest of the attributes and the end of the line */
    if(end && !strncmp(end, label, sizeof(label) - 1))
      end = quoted_end(end + sizeof(label) - 1);
    else
      end = NULL;
    if(end)
      end = strchr(end, '\n');
    if(!end || strncmp(end - 3, " ];", 3)) {
      fprintf(stderr, "%s: cannot read the line at\n%s\n", name, line);
      return failures + 1;
    }

    for(i = 0; i < n; i++) {
      size_t length = (size_t)(quoted_end(ids[i]) - ids[i]);
      int count = count_definitions(document, ids[i], length);

      if(count != 1) {
        fprintf(stderr, "%s: %d definitions, expected 1, of node %.*s\n",
                name, count, (int)length, ids[i]);
        failures++;
      }
    }
  }

  if(edges != expected_edges || nodes != expected_nodes) {
    fprintf(stderr, "%s: %d edges and %d definitions, expected %d and %d\n",
            name, edges, nodes, expected_edges, expected_nodes);
    failures++;
  }
  return failures;
}


static int
check_same(const char *name, const char *document, const char *expected)
{
  if(document && !strcmp(document, expected))
    return 0;
  fprintf(stderr, "%s: expected document\n%s\ngot\n%s\n", name, expected,
          document ? document : "(missing)");
  return 1;
}


static raptor_term*
make_term(raptor_world *world, const char *value, const char *datatype,
          const char *language)
{
  raptor_uri *uri = NULL;
  raptor_term *term;

  if(!strncmp(value, "_:", 2))
    return raptor_new_term_from_blank(world, (const unsigned char*)value + 2);
  if(*value != '\'')
    return raptor_new_term_from_uri_string(world, (const unsigned char*)value);

  if(datatype) {
    uri = raptor_new_uri(world, (const unsigned char*)datatype);
    if(!uri)
      return NULL;
  }
  term = raptor_new_term_from_literal(world, (const unsigned char*)value + 1,
                                      uri, (const unsigned char*)language);
  if(uri)
    raptor_free_uri(uri);
  return term;
}


static int
run_step(raptor_world *world, raptor_serializer *serializer, const step *s)
{
  raptor_statement statement;
  int rc;

  if(s->prefix) {
    raptor_uri *uri = raptor_new_uri(world, (const unsigned char*)s->subject);

    if(!uri)
      return 1;
    rc = raptor_serializer_set_namespace(serializer, uri,
                                         (const unsigned char*)s->prefix);
    raptor_free_uri(uri);
    if(rc != s->rc)
      fprintf(stderr, "Declaring %s as %s returned %d, expected %d\n",
              s->prefix, s->subject, rc, s->rc);
    return rc != s->rc;
  }

  raptor_statement_init(&statement, world);
  statement.subject = make_term(world, s->subject, NULL, NULL);
  statement.predicate = make_term(world, s->predicate, NULL, NULL);
  statement.object = make_term(world, s->object, s->datatype, s->language);
  rc = !statement.subject || !statement.predicate || !statement.object ||
       raptor_serializer_serialize_statement(serializer, &statement);
  raptor_statement_clear(&statement);
  return rc;
}


static int
run_test(raptor_world *world, const test_case *test)
{
  raptor_serializer *serializer = raptor_new_serializer(world, "dot");
  raptor_uri *base_uri = NULL;
  void *document = NULL;
  int failures;
  int i;

  failures = !serializer;
  if(!failures && test->base) {
    base_uri = raptor_new_uri(world, (const unsigned char*)test->base);
    failures = !base_uri;
  }
  if(!failures)
    failures = raptor_serializer_start_to_string(serializer, base_uri,
                                                 &document, NULL);
  for(i = 0; !failures && i < MAX_STEPS && test->steps[i].subject; i++)
    failures = run_step(world, serializer, &test->steps[i]);
  if(!failures)
    failures = raptor_serializer_serialize_end(serializer);

  if(failures || !document)
    fprintf(stderr, "%s: could not write the document\n", test->name);
  else {
    failures = check_structure(test->name, (const char*)document,
                               test->edges, test->nodes);
    for(i = 0; i < MAX_EXPECTED && test->expected[i]; i++) {
      int count = count_string((const char*)document, test->expected[i]);

      if(count != 1) {
        fprintf(stderr, "%s: found %d times, expected 1:\n%s\n", test->name,
                count, test->expected[i]);
        failures++;
      }
    }
    if(failures)
      fprintf(stderr, "%s: %d checks failed in document\n%s\n", test->name,
              failures, (const char*)document);
  }

  if(serializer)
    raptor_free_serializer(serializer);
  if(document)
    raptor_free_memory(document);
  if(base_uri)
    raptor_free_uri(base_uri);
  return failures;
}


/* Write the statements with each namespace declared before the
 * statement at its position, or after the last one, and check the
 * document.  The namespaces are declared in order or in reverse. */
static int
test_order(raptor_world *world, const int *positions, int reversed)
{
  raptor_serializer *serializer = raptor_new_serializer(world, "dot");
  void *document = NULL;
  char name[64];
  int failed;
  int s;
  int n;

  raptor_snprintf(name, sizeof(name), "namespaces at %d, %d and %d%s",
                  positions[0], positions[1], positions[2],
                  reversed ? ", reversed" : "");

  failed = !serializer ||
           raptor_serializer_start_to_string(serializer, NULL, &document,
                                             NULL);
  for(s = 0; !failed && s <= ORDER_STATEMENTS; s++) {
    for(n = 0; !failed && n < ORDER_NAMESPACES; n++) {
      int which = reversed ? ORDER_NAMESPACES - 1 - n : n;

      if(positions[which] == s)
        failed = run_step(world, serializer, &order_namespaces[which]);
    }
    if(!failed && s < ORDER_STATEMENTS)
      failed = run_step(world, serializer, &order_statements[s]);
  }
  if(!failed)
    failed = raptor_serializer_serialize_end(serializer);

  if(failed || !document) {
    fprintf(stderr, "%s: could not write the document\n", name);
    failed = 1;
  } else {
    const char *legend = reversed ? order_legend_reversed : order_legend;
    size_t body_len = sizeof(order_body) - 1;

    if(strncmp((const char*)document, order_body, body_len) ||
       strcmp((const char*)document + body_len, legend)) {
      fprintf(stderr, "%s: expected document\n%s%s\ngot\n%s\n", name,
              order_body, legend, (const char*)document);
      failed = 1;
    }
  }

  if(serializer)
    raptor_free_serializer(serializer);
  if(document)
    raptor_free_memory(document);
  return failed;
}


/* Every way of placing the three declarations, in their order, among
 * the statements: all first, all last and each split between */
static int
test_orders(raptor_world *world)
{
  int positions[ORDER_NAMESPACES];
  int failures = 0;

  for(positions[0] = 0; positions[0] <= ORDER_STATEMENTS; positions[0]++) {
    for(positions[1] = positions[0]; positions[1] <= ORDER_STATEMENTS;
        positions[1]++) {
      for(positions[2] = positions[1]; positions[2] <= ORDER_STATEMENTS;
          positions[2]++)
        failures += test_order(world, positions, 0);
    }
  }

  /* The other order of declaration, first, last and spread out */
  positions[0] = positions[1] = positions[2] = 0;
  failures += test_order(world, positions, 1);
  positions[0] = positions[1] = positions[2] = ORDER_STATEMENTS;
  failures += test_order(world, positions, 1);
  positions[0] = 5;
  positions[1] = 3;
  positions[2] = 1;
  failures += test_order(world, positions, 1);

  return failures;
}


static void
issue159_namespace_handler(void *user_data, raptor_namespace *nspace)
{
  parse_state *state = (parse_state*)user_data;

  raptor_serializer_set_namespace_from_namespace(state->serializer, nspace);
}


static void
issue159_statement_handler(void *user_data, raptor_statement *statement)
{
  parse_state *state = (parse_state*)user_data;

  if(raptor_serializer_serialize_statement(state->serializer, statement))
    state->failures++;
}


static int
test_rdfxml(raptor_world *world)
{
  raptor_uri *base_uri = raptor_new_uri(world, (const unsigned char*)EG);
  raptor_parser *parser = raptor_new_parser(world, "rdfxml");
  parse_state state = { NULL, 0 };
  void *document = NULL;
  int failures = 1;

  state.serializer = raptor_new_serializer(world, "dot");
  if(base_uri && parser && state.serializer) {
    raptor_parser_set_namespace_handler(parser, &state,
                                        issue159_namespace_handler);
    raptor_parser_set_statement_handler(parser, &state,
                                        issue159_statement_handler);
    failures = raptor_serializer_start_to_string(state.serializer, base_uri,
                                                 &document, NULL) ||
               raptor_parser_parse_start(parser, base_uri) ||
               raptor_parser_parse_chunk(parser,
                                         (const unsigned char*)rdfxml_content,
                                         strlen(rdfxml_content), 1) ||
               raptor_serializer_serialize_end(state.serializer) ||
               state.failures;
  }

  if(failures)
    fprintf(stderr, "RDF/XML: could not write the document\n");
  else
    failures = check_same("RDF/XML", (const char*)document, rdfxml_document) +
               check_structure("RDF/XML", (const char*)document, 4, 4);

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


/* Write one document of a serializer that may have written others.  If
 * expected is NULL the document is started, given its steps and left
 * without an end. */
static int
write_steps(raptor_world *world, raptor_serializer *serializer,
            const char *name, const step *steps, int count,
            const char *expected)
{
  void *document = NULL;
  int failed;
  int i;

  failed = raptor_serializer_start_to_string(serializer, NULL, &document,
                                             NULL);
  for(i = 0; !failed && i < count; i++)
    failed = run_step(world, serializer, &steps[i]);
  if(failed)
    fprintf(stderr, "%s: could not write the document\n", name);
  else if(expected)
    failed = raptor_serializer_serialize_end(serializer) ||
             check_same(name, (const char*)document, expected);

  if(document)
    raptor_free_memory(document);
  return failed;
}


static int
test_second_document(raptor_world *world)
{
  raptor_serializer *serializer = raptor_new_serializer(world, "dot");
  int failures;

  if(!serializer)
    return 1;

  failures = write_steps(world, serializer, "first document", first_steps, 2,
                         first_document);
  failures += write_steps(world, serializer, "second document", second_steps,
                          2, second_document);
  /* A document that does not end leaves nothing for the next one.  The
   * namespaces were declared by the documents before. */
  failures += write_steps(world, serializer, "abandoned document",
                          first_steps, 1, NULL);
  failures += write_steps(world, serializer, "document after an abandoned one",
                          second_steps, 1, second_document);

  raptor_free_serializer(serializer);
  return failures;
}


/* A statement that cannot be drawn fails, and so does its document.
 * The object is a term of no type, which no constructor makes. */
static int
test_failed_statement(raptor_world *world, int *logs)
{
  raptor_serializer *serializer = raptor_new_serializer(world, "dot");
  raptor_statement statement;
  raptor_term unknown;
  void *document = NULL;
  int failures = 0;

  memset(&unknown, 0, sizeof(unknown));
  unknown.world = world;
  unknown.usage = 1;
  unknown.type = RAPTOR_TERM_TYPE_UNKNOWN;

  raptor_statement_init(&statement, world);
  statement.subject = make_term(world, EX_NS "s", NULL, NULL);
  statement.predicate = make_term(world, EX_NS "p", NULL, NULL);
  statement.object = &unknown;

  if(!serializer || !statement.subject || !statement.predicate ||
     raptor_serializer_start_to_string(serializer, NULL, &document, NULL)) {
    fprintf(stderr, "Failed to create the failed statement test objects\n");
    failures = 1;
  } else {
    int logs_before = *logs;

    if(!raptor_serializer_serialize_statement(serializer, &statement)) {
      fprintf(stderr, "A statement with an unknown term did not fail\n");
      failures++;
    }
    if(*logs != logs_before + 1) {
      fprintf(stderr, "A statement with an unknown term logged %d errors\n",
              *logs - logs_before);
      failures++;
    }
    if(!raptor_serializer_serialize_end(serializer) || document) {
      fprintf(stderr, "A document with a failed statement did not fail\n");
      failures++;
    }
  }

  /* The unknown term is not one to free */
  statement.object = NULL;
  raptor_statement_clear(&statement);
  if(serializer)
    raptor_free_serializer(serializer);
  if(document)
    raptor_free_memory(document);
  return failures;
}


int
main(int argc, char **argv)
{
  raptor_world *world;
  size_t i;
  int logs = 0;
  int failures = 0;

  (void)argc;
  (void)argv;

  world = raptor_new_world();
  if(!world || raptor_world_open(world))
    return 1;
  raptor_world_set_log_handler(world, &logs, issue159_log_handler);

  if(!raptor_world_is_serializer_name(world, "dot"))
    fprintf(stderr, "Skipping: the dot serializer is not built\n");
  else {
    failures += test_orders(world);
    for(i = 0; i < sizeof(test_cases) / sizeof(test_cases[0]); i++)
      failures += run_test(world, &test_cases[i]);
    failures += test_second_document(world);
    failures += test_failed_statement(world, &logs);
    if(raptor_world_is_parser_name(world, "rdfxml"))
      failures += test_rdfxml(world);
    else
      fprintf(stderr, "Skipping part: the RDF/XML parser is not built\n");

    /* The failed statement is the only thing that is reported */
    if(logs != 1) {
      fprintf(stderr, "%d warnings or errors were logged, expected 1\n",
              logs);
      failures++;
    }
  }

  raptor_free_world(world);

  return failures != 0;
}
