/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * parser_cleanup.c - Raptor test that parsers clean up on odd input
 *
 * Each input below once leaked memory or crashed a parser.  They were
 * found by fuzzing the RDF/JSON, RSS tag soup and RDFa parsers.  The
 * parse results are not checked; the test passes if nothing crashes,
 * and a build with a leak checker such as LeakSanitizer or valgrind
 * fails it if memory is leaked.
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

typedef struct {
  const char *name;
  const char *syntax;
  const char *content;
} test_case;

static const test_case test_cases[] = {
  /* RDF/JSON: a repeated key leaked the earlier value */
  { "repeated value key", "json",
    "{ \"triples\" : [ { \"subject\" : { \"type\" : \"uri\","
    " \"value\" : \"http://example.org/a\","
    " \"value\" : \"http://example.org/b\" } } ] }" },
  { "repeated lang and datatype keys", "json",
    "{ \"http://example.org/s\" : { \"http://example.org/p\" : [ {"
    " \"type\" : \"literal\", \"value\" : \"x\","
    " \"lang\" : \"en\", \"lang\" : \"fr\","
    " \"datatype\" : \"http://example.org/d1\","
    " \"datatype\" : \"http://example.org/d2\" } ] } }" },

  /* RSS tag soup: elements still open at the end of input leaked */
  { "input ending inside a tag", "rss-tag-soup",
    "<s" },
  { "unclosed elements", "rss-tag-soup",
    "<rss><channel><title>t" },
  { "unclosed XML content", "rss-tag-soup",
    "<feed xmlns=\"http://www.w3.org/2005/Atom\"><entry>"
    "<content type=\"xhtml\"><div><p>text" },

  /* RSS tag soup: a second identifier for an item leaked the first */
  { "two channels with about", "rss-tag-soup",
    "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\""
    " xmlns=\"http://purl.org/rss/1.0/\">"
    "<channel rdf:about=\"http://example.org/a\"><title>a</title></channel>"
    "<channel rdf:about=\"http://example.org/b\"><title>b</title></channel>"
    "</rdf:RDF>" },
  { "about attributes in two namespaces", "rss-tag-soup",
    "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\""
    " xmlns:x=\"http://example.org/ns#\""
    " xmlns=\"http://purl.org/rss/1.0/\">"
    "<channel rdf:about=\"http://example.org/a\""
    " x:about=\"http://example.org/b\"><title>a</title></channel>"
    "</rdf:RDF>" },
  { "channel with link and atom id", "rss-tag-soup",
    "<rss xmlns:atom=\"http://www.w3.org/2005/Atom\"><channel>"
    "<title>t</title><link>http://example.org/link</link>"
    "<atom:id>http://example.org/id</atom:id>"
    "</channel></rss>" },

  /* RDFa: a namespace declared with an empty URI was used as NULL */
  { "empty default namespace", "rdfa",
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<html xmlns=\"\"><body>"
    "<span property=\"http://example.org/p\">text</span>"
    "</body></html>" },

  /* RDFa: attributes with the same local name leaked the first value */
  { "RDFa attributes in two namespaces", "rdfa",
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<html xmlns=\"http://www.w3.org/1999/xhtml\""
    " xmlns:x=\"http://example.org/ns#\"><body>"
    "<a about=\"http://example.org/a\" x:about=\"http://example.org/b\""
    " rel=\"x:r1\" x:rel=\"x:r2\" rev=\"x:r3\" x:rev=\"x:r4\""
    " typeof=\"x:T1\" x:typeof=\"x:T2\""
    " property=\"x:p1\" x:property=\"x:p2\""
    " datatype=\"x:d1\" x:datatype=\"x:d2\""
    " resource=\"http://example.org/c\" x:resource=\"http://example.org/d\""
    " href=\"http://example.org/e\" x:href=\"http://example.org/f\""
    " src=\"http://example.org/g\" x:src=\"http://example.org/h\">text</a>"
    "</body></html>" }
};

static void
cleanup_log_handler(void *user_data, raptor_log_message *message)
{
  (void)user_data;
  (void)message;
}

static void
cleanup_statement_handler(void *user_data, raptor_statement *statement)
{
  (void)user_data;
  (void)statement;
}

int
main(int argc, char **argv)
{
  raptor_world *world;
  raptor_uri *base_uri = NULL;
  size_t i;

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

  /* errors are expected for most of the inputs */
  raptor_world_set_log_handler(world, NULL, cleanup_log_handler);

  for(i = 0; i < sizeof(test_cases) / sizeof(test_cases[0]); i++) {
    const test_case *test = &test_cases[i];
    raptor_parser *parser;

    /* a parser that is not built in is skipped */
    if(!raptor_world_is_parser_name(world, test->syntax))
      continue;

    parser = raptor_new_parser(world, test->syntax);
    if(!parser) {
      fprintf(stderr, "%s: failed to create %s parser\n", test->name,
              test->syntax);
      raptor_free_uri(base_uri);
      raptor_free_world(world);
      return 1;
    }
    raptor_parser_set_statement_handler(parser, NULL,
                                        cleanup_statement_handler);

    if(!raptor_parser_parse_start(parser, base_uri))
      (void)raptor_parser_parse_chunk(parser,
                                      (const unsigned char*)test->content,
                                      strlen(test->content), 1);
    raptor_free_parser(parser);
  }

  raptor_free_uri(base_uri);
  raptor_free_world(world);

  return 0;
}
