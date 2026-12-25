/* Issue 167 - A guess parser must select a syntax for each document. */

#include <stdio.h>
#include <string.h>
#include "raptor2.h"

static void
count_statement(void *data, raptor_statement *statement)
{
  (void)statement;
  (*(int*)data)++;
}

static int
parse_document(raptor_world *world, raptor_parser *parser,
               const char *uri, const char *content, const char *syntax)
{
  raptor_uri *base = raptor_new_uri(world, (const unsigned char*)uri);
  int count = 0;
  int failed = 1;
  int rc;

  raptor_parser_set_statement_handler(parser, &count, count_statement);
  if(!base || raptor_parser_parse_start(parser, base))
    goto tidy;
  if(strcmp(raptor_parser_get_name(parser), "guess") ||
     !raptor_uri_equals(raptor_parser_get_locator(parser)->uri, base))
    goto tidy;

  rc = raptor_parser_parse_chunk(parser, (const unsigned char*)content,
                                 strlen(content), 1);
  if(syntax)
    failed = rc || count != 1 || strcmp(raptor_parser_get_name(parser), syntax);
  else
    failed = !rc || count || strcmp(raptor_parser_get_name(parser), "guess");

  tidy:
  if(failed)
    fprintf(stderr, "Unexpected guess parser state for %s\n", uri);
  if(base)
    raptor_free_uri(base);
  return failed;
}

int
main(void)
{
  static const char nt[] = "<urn:s> <urn:p> <urn:o> .\n";
  static const char xml[] =
    "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#' "
    "xmlns:e='urn:example:'><rdf:Description rdf:about='s'>"
    "<e:p>value</e:p></rdf:Description></rdf:RDF>";
  raptor_world *world = raptor_new_world();
  raptor_parser *parser;
  int failed = 1;

  if(!world)
    return 1;
  if(!raptor_world_open(world)) {
    parser = raptor_new_parser(world, "guess");
    if(parser) {
      failed = parse_document(world, parser, "http://example.org/a.nt",
                              nt, "ntriples") ||
               parse_document(world, parser, "http://example.org/b.rdf",
                              xml, "rdfxml") ||
               parse_document(world, parser, "http://example.org/c.rdf",
                              xml, "rdfxml") ||
               parse_document(world, parser, "http://example.org/unknown",
                              "?", NULL) ||
               parse_document(world, parser, "http://example.org/d.nt",
                              nt, "ntriples");
      raptor_free_parser(parser);
    }
  }
  raptor_free_world(world);
  return failed;
}
