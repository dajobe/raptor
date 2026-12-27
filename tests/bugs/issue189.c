/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue189.c - RDF/XML skips an invalid element and nothing else
 *
 * An application that lets a parse continue after an error gets every
 * statement outside the invalid element and none from inside it.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define RDF_NS "http://www.w3.org/1999/02/22-rdf-syntax-ns#"

#define RDF_START "<rdf:RDF xmlns:rdf='" RDF_NS "' xmlns:e='e:'>\n"
#define RDF_END "</rdf:RDF>\n"
#define BEFORE "<rdf:Description rdf:about='a:'><e:p>1</e:p></rdf:Description>\n"
#define AFTER "<rdf:Description rdf:about='z:'><e:p>9</e:p></rdf:Description>\n"

/* Put XML between two valid nodes, or between two valid properties */
#define NODE(xml) RDF_START BEFORE xml AFTER RDF_END
#define PROPERTY(xml) \
  NODE("<rdf:Description rdf:about='m:'><e:q>2</e:q>" xml \
       "<e:r>8</e:r></rdf:Description>\n")

#define NODE_OUT(out) "a: e:p '1'\n" out "z: e:p '9'\n"
#define PROPERTY_OUT(out) NODE_OUT("m: e:q '2'\n" out "m: e:r '8'\n")

/* Content with several levels, to be skipped with what it is in */
#define NESTED "<e:x>bad</e:x><e:y><e:T><e:z>bad</e:z></e:T></e:y>"

typedef struct {
  const char *label;
  const char *xml;
  /* one line for each statement, with blank nodes written as _ */
  const char *expected;
  int errors;
} test_case;

static const test_case cases[] = {
  /* node elements */
  { "node with an illegal rdf:ID",
    NODE("<rdf:Description rdf:ID='1bad'>" NESTED "</rdf:Description>"),
    NODE_OUT(""), 1 },
  { "empty typed node with an illegal rdf:ID",
    NODE("<e:T rdf:ID='1bad'/>"),
    NODE_OUT(""), 1 },
  { "node with a duplicate rdf:ID",
    NODE("<rdf:Description rdf:ID='d'><e:p>5</e:p></rdf:Description>"
         "<rdf:Description rdf:ID='d'>" NESTED "</rdf:Description>"),
    NODE_OUT("b:#d e:p '5'\n"), 1 },
  { "node with an illegal rdf:nodeID",
    NODE("<rdf:Description rdf:nodeID='1bad'>" NESTED "</rdf:Description>"),
    NODE_OUT(""), 1 },
  { "forbidden node element",
    NODE("<rdf:li>" NESTED "</rdf:li>"),
    NODE_OUT(""), 1 },
  { "node without a namespace",
    NODE("<foo>" NESTED "</foo>"),
    NODE_OUT(""), 1 },
  { "node with rdf:aboutEach, which is only a warning",
    NODE("<rdf:Description rdf:aboutEach='x:'>" NESTED "</rdf:Description>"),
    NODE_OUT(""), 0 },
  { "two invalid nodes",
    NODE("<e:T rdf:ID='1bad'/><e:T rdf:ID='2bad'>" NESTED "</e:T>"),
    NODE_OUT(""), 2 },

  /* property elements */
  { "property with an illegal rdf:ID",
    PROPERTY("<e:b rdf:ID='1bad'>bad</e:b>"),
    PROPERTY_OUT(""), 1 },
  { "property with an illegal rdf:ID and a node",
    PROPERTY("<e:b rdf:ID='1bad'><e:T>" NESTED "</e:T></e:b>"),
    PROPERTY_OUT(""), 1 },
  { "forbidden property element",
    PROPERTY("<rdf:Description>bad</rdf:Description>"),
    PROPERTY_OUT(""), 1 },
  { "property without a namespace",
    PROPERTY("<foo>bad</foo>"),
    PROPERTY_OUT(""), 1 },
  { "property with an illegal rdf:nodeID",
    PROPERTY("<e:b rdf:nodeID='1bad'/>"),
    PROPERTY_OUT(""), 1 },
  { "literal property with property attributes",
    PROPERTY("<e:b e:c='bad'>bad</e:b>"),
    PROPERTY_OUT(""), 1 },
  { "property in rdf:parseType='Resource'",
    PROPERTY("<e:o rdf:parseType='Resource'><e:i>3</e:i>"
             "<e:b rdf:ID='1bad'>bad</e:b><e:j>4</e:j></e:o>"),
    PROPERTY_OUT("_ e:i '3'\n_ e:j '4'\nm: e:o _\n"), 1 },

  /* attributes that conflict with rdf:parseType */
  { "rdf:parseType='Literal' with rdf:resource",
    PROPERTY("<e:b rdf:parseType='Literal' rdf:resource='x:'><i>bad</i></e:b>"
             "<e:o rdf:parseType='Literal'><i>ok</i></e:o>"),
    PROPERTY_OUT("m: e:o '<i>ok</i>'\n"), 1 },
  { "rdf:parseType='Collection' with rdf:resource",
    PROPERTY("<e:b rdf:parseType='Collection' rdf:resource='x:'>"
             "<e:T>" NESTED "</e:T></e:b>"),
    PROPERTY_OUT(""), 1 },
  { "rdf:parseType='Resource' with rdf:resource keeps its content",
    PROPERTY("<e:o rdf:parseType='Resource' rdf:resource='x:'>"
             "<e:i>3</e:i></e:o>"),
    PROPERTY_OUT("_ e:i '3'\nm: e:o _\n"), 1 },

  /* a property whose object is an invalid node has no statement */
  { "object with an illegal rdf:ID",
    PROPERTY("<e:o><e:T rdf:ID='1bad'>" NESTED "</e:T></e:o>"),
    PROPERTY_OUT(""), 1 },
  { "indented object with an illegal rdf:ID",
    PROPERTY("<e:o>\n  <e:T rdf:ID='1bad'>" NESTED "</e:T>\n</e:o>"),
    PROPERTY_OUT(""), 1 },
  { "object with an illegal rdf:ID in a reified property",
    PROPERTY("<e:o rdf:ID='r'><e:T rdf:ID='1bad'/></e:o>"),
    PROPERTY_OUT(""), 1 },
  { "second object",
    PROPERTY("<e:o><rdf:Description rdf:about='g:'/>"
             "<e:T>" NESTED "</e:T></e:o>"),
    PROPERTY_OUT("m: e:o g:\n"), 1 },
  { "node in a property with rdf:resource",
    PROPERTY("<e:o rdf:resource='g:'><e:T>" NESTED "</e:T></e:o>"),
    PROPERTY_OUT("m: e:o g:\n"), 1 },

  /* positions in containers and collections */
  { "rdf:li with an illegal rdf:ID keeps later ordinals",
    PROPERTY("<rdf:li>3</rdf:li><rdf:li rdf:ID='1bad'>bad</rdf:li>"
             "<rdf:li><e:T rdf:ID='2bad'/></rdf:li><rdf:li>6</rdf:li>"),
    PROPERTY_OUT("m: " RDF_NS "_1 '3'\nm: " RDF_NS "_4 '6'\n"), 2 },
  { "item of rdf:parseType='Collection'",
    PROPERTY("<e:o rdf:parseType='Collection'>"
             "<rdf:Description rdf:about='g:'/>"
             "<e:T rdf:ID='1bad'>" NESTED "</e:T>"
             "<rdf:Description rdf:about='h:'/></e:o>"),
    PROPERTY_OUT("_ " RDF_NS "first g:\n_ " RDF_NS "first h:\n"
                 "_ " RDF_NS "rest _\n_ " RDF_NS "rest " RDF_NS "nil\n"
                 "m: e:o _\n"), 1 },

  /* A root element with no namespace is only a warning and the RDF
   * inside it is still read. */
  { "RDF inside a root element without a namespace",
    "<foo>" NODE("<e:T rdf:ID='1bad'>" NESTED "</e:T>") "</foo>",
    NODE_OUT(""), 1 },

  { NULL, NULL, NULL, 0 }
};

typedef struct {
  raptor_parser *parser;
  char statements[2048];
  size_t length;
  int errors;
  int abort_on_error;
} result;


static void
add(result *r, const char *string)
{
  size_t len = strlen(string);

  if(r->length + len < sizeof(r->statements)) {
    memcpy(r->statements + r->length, string, len + 1);
    r->length += len;
  }
}


static void
add_term(result *r, raptor_term *term)
{
  if(term->type == RAPTOR_TERM_TYPE_URI)
    add(r, (const char*)raptor_uri_as_string(term->value.uri));
  else if(term->type == RAPTOR_TERM_TYPE_LITERAL) {
    add(r, "'");
    add(r, (const char*)term->value.literal.string);
    add(r, "'");
  } else
    add(r, "_");
}


static void
statement_handler(void *data, raptor_statement *statement)
{
  result *r = (result*)data;

  add_term(r, statement->subject);
  add(r, " ");
  add_term(r, statement->predicate);
  add(r, " ");
  add_term(r, statement->object);
  add(r, "\n");
}


static void
log_handler(void *data, raptor_log_message *message)
{
  result *r = (result*)data;

  if(message->level < RAPTOR_LOG_LEVEL_ERROR)
    return;
  r->errors++;
  if(r->abort_on_error)
    raptor_parser_parse_abort(r->parser);
}


/* Parse XML in chunks of SIZE bytes, or in one chunk if SIZE is 0 */
static int
parse(result *r, raptor_uri *base, const char *xml, size_t size)
{
  size_t len = strlen(xml);
  int rc = raptor_parser_parse_start(r->parser, base);

  if(!size)
    size = len;
  while(!rc && len) {
    size_t n = len < size ? len : size;

    rc = raptor_parser_parse_chunk(r->parser, (const unsigned char*)xml, n,
                                   n == len);
    xml += n;
    len -= n;
  }
  return rc;
}


static int
check(result *r, raptor_uri *base, const test_case *test, size_t size)
{
  int rc;

  r->statements[0] = '\0';
  r->length = 0;
  r->errors = 0;
  rc = parse(r, base, test->xml, size);
  if(rc || r->errors != test->errors ||
     raptor_parser_get_error_count(r->parser) != test->errors ||
     strcmp(r->statements, test->expected)) {
    fprintf(stderr, "%s, chunk size %u: returned %d with %d errors, "
            "expected 0 with %d\nstatements:\n%sexpected:\n%s",
            test->label, (unsigned int)size, rc, r->errors, test->errors,
            r->statements, test->expected);
    return 1;
  }
  return 0;
}


int
main(void)
{
  raptor_world *world = raptor_new_world();
  raptor_uri *base = NULL;
  result r;
  const test_case *test;
  int failures = 1;

  memset(&r, 0, sizeof(r));
  if(!world || raptor_world_open(world))
    goto tidy;
  raptor_world_set_log_handler(world, &r, log_handler);
  r.parser = raptor_new_parser(world, "rdfxml");
  base = raptor_new_uri(world, (const unsigned char*)"b:");
  if(!r.parser || !base)
    goto tidy;
  raptor_parser_set_statement_handler(r.parser, &r, statement_handler);

  failures = 0;
  for(test = cases; test->label; test++) {
    failures += check(&r, base, test, 0);
    failures += check(&r, base, test, 1);
  }

  /* An abort in the error handler still ends the parse there */
  r.abort_on_error = 1;
  for(test = cases; test->label; test++) {
    if(!test->errors)
      continue;
    r.statements[0] = '\0';
    r.length = 0;
    r.errors = 0;
    if(!parse(&r, base, test->xml, 0) || r.errors != 1 ||
       strstr(r.statements, "z: ")) {
      fprintf(stderr, "%s: continued after an abort with %d errors\n%s",
              test->label, r.errors, r.statements);
      failures++;
    }
  }

  tidy:
  if(base)
    raptor_free_uri(base);
  if(r.parser)
    raptor_free_parser(r.parser);
  if(world)
    raptor_free_world(world);
  return failures ? 1 : 0;
}
