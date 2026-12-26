/* Issue 168 - A response's Content-Type belongs to one guess only. */
#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif
#include <stdio.h>
#include <string.h>
#include "raptor2.h"
#include "raptor_internal.h"

int
main(void)
{
  static const unsigned char document[] = "# comment\n";
  raptor_world *world = raptor_new_world();
  raptor_parser *parser = NULL;
  raptor_uri *base = NULL;
  int failed = 1;

  if(!world)
    return 1;
  if(raptor_world_open(world))
    goto tidy;
  parser = raptor_new_parser(world, "guess");
  base = raptor_new_uri(world, (const unsigned char*)"http://example.org/doc");
  if(!parser || !base)
    goto tidy;

  /* HTTP headers arrive before the first body bytes start the parser.
   * Neither the URI nor the comment identifies a syntax. */
  parser->factory->content_type_handler(parser, "application/rdf+xml");
  parser->factory->content_type_handler(parser,
                                        "application/n-triples; charset=utf-8");
  if(raptor_parser_parse_start(parser, base) ||
     raptor_parser_parse_chunk(parser, document, sizeof(document) - 1, 1) ||
     strcmp(raptor_parser_get_name(parser), "ntriples")) {
    fprintf(stderr, "Failed to use the last Content-Type\n");
    goto tidy;
  }

  if(raptor_parser_parse_start(parser, base) ||
     !raptor_parser_parse_chunk(parser, document, sizeof(document) - 1, 1) ||
     strcmp(raptor_parser_get_name(parser), "guess")) {
    fprintf(stderr, "Reused Content-Type on an untyped document\n");
    goto tidy;
  }
  /* A fetch can also fail after headers but before the first chunk. */
  parser->factory->content_type_handler(parser, "application/n-triples");
  parser->factory->content_type_handler(parser, NULL);
  if(raptor_parser_parse_start(parser, base) ||
     !raptor_parser_parse_chunk(parser, document, sizeof(document) - 1, 1)) {
    fprintf(stderr, "Reused Content-Type after an aborted fetch\n");
    goto tidy;
  }

  /* An application can abort before the first chunk selects a parser. */
  parser->factory->content_type_handler(parser, "application/n-triples");
  if(raptor_parser_parse_start(parser, base))
    goto tidy;
  raptor_parser_parse_abort(parser);
  if(!raptor_parser_parse_chunk(parser, document, sizeof(document) - 1, 1) ||
     strcmp(raptor_parser_get_name(parser), "guess")) {
    fprintf(stderr, "Selected a parser after an early abort\n");
    goto tidy;
  }
  if(raptor_parser_parse_start(parser, base) ||
     !raptor_parser_parse_chunk(parser, document, sizeof(document) - 1, 1) ||
     strcmp(raptor_parser_get_name(parser), "guess")) {
    fprintf(stderr, "Reused Content-Type after an early abort\n");
    goto tidy;
  }
  failed = 0;

  tidy:
  if(base)
    raptor_free_uri(base);
  if(parser)
    raptor_free_parser(parser);
  raptor_free_world(world);
  return failed;
}
