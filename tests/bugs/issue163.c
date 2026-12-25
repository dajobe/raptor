/* Issue 163 - Only the final response can supply the Content-Type. */
#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif
#include <stdio.h>
#include <string.h>
#include "raptor2.h"
#include "raptor_internal.h"

typedef struct {
  const char* expected_type;
  int abort_on_type;
  int type_calls;
  int body_calls;
  int failed;
  raptor_parse_bytes_context parser;
} response_test;

static void
check_type(raptor_www* www, void* userdata, const char* type)
{
  response_test* test = (response_test*)userdata;
  test->type_calls++;
  if(!test->expected_type || strcmp(type, test->expected_type) || test->body_calls)
    test->failed = 1;
  if(test->abort_on_type)
    raptor_www_abort(www, "Testing abort from Content-Type handler");
}

static void
check_body(raptor_www* www, void* userdata, const void* ptr,
           size_t size, size_t nmemb)
{
  response_test* test = (response_test*)userdata;
  if(test->type_calls != (test->expected_type != NULL))
    test->failed = 1;
  test->body_calls++;
  raptor_parser_parse_uri_write_bytes(www, &test->parser, ptr, size, nmemb);
}

static int
send_header(raptor_www* www, const char* header)
{
  size_t len = strlen(header);
  return raptor_www_curl_header_callback((void*)header, 1, len, www) != len;
}

static int
test_response(raptor_world* world, const char* expected_type, int empty, int abort)
{
  static const char body[] = "# comment\n";
  const char* final_uri = expected_type ? "http://example.org/doc" :
                                        "http://example.org/doc.nt";
  response_test test = { 0 };
  raptor_www* www = raptor_new_www(world);
  size_t expected_bytes = empty || abort ? 0 : sizeof(body) - 1;
  int failed = 1;

  if(!www)
    return 1;
  test.expected_type = expected_type;
  test.abort_on_type = abort;
  test.parser.rdf_parser = raptor_new_parser(world, "guess");
  if(!test.parser.rdf_parser)
    goto tidy;
  raptor_www_set_content_type_handler(www, check_type, &test);
  raptor_www_set_write_bytes_handler(www, check_body, &test);

  if(send_header(www, "HTTP/1.1 302 Found\r\n") ||
     send_header(www, "Content-Type: application/rdf+xml\r\n") ||
     send_header(www, "Location: /doc\r\n") ||
     send_header(www, "\r\n") ||
     send_header(www, "HTTP/2 103\r\n") ||
     send_header(www, "Content-Type: text/html\r\n") ||
     send_header(www, "\r\n") ||
     send_header(www, "HTTP/2 200\r\n")) {
    fprintf(stderr, "Failed to receive response headers\n");
    goto tidy;
  }
  if(www->type || test.type_calls) {
    fprintf(stderr, "Observed an intermediate response's Content-Type\n");
    goto tidy;
  }
  if((expected_type && send_header(www, "Content-Type: application/n-triples\r\n")) ||
     send_header(www, "\r\n") || test.type_calls) {
    fprintf(stderr, "Reported Content-Type before body delivery\n");
    goto tidy;
  }

  /* For an empty chunked response, trailers can precede completion. */
  if(empty && send_header(www, "Content-Type: text/html\r\n"))
    goto tidy;
  if(!empty && raptor_www_curl_receive(www, final_uri, body, 1,
                                      sizeof(body) - 1) != expected_bytes)
    goto tidy;
  raptor_www_curl_receive(www, final_uri, NULL, 0, 0);

  if(test.failed || test.type_calls != (expected_type != NULL) ||
     test.body_calls != (expected_bytes != 0) || www->failed != abort ||
     www->total_bytes != expected_bytes ||
     (expected_type ? (!www->type || strcmp(www->type, expected_type)) :
                      www->type != NULL)) {
    fprintf(stderr, "Unexpected final Content-Type or callback sequence\n");
    goto tidy;
  }
  if(expected_bytes &&
     (raptor_parser_parse_chunk(test.parser.rdf_parser, NULL, 0, 1) ||
      strcmp(raptor_parser_get_name(test.parser.rdf_parser), "ntriples"))) {
    fprintf(stderr, "Guess parser did not select N-Triples\n");
    goto tidy;
  }
  failed = 0;

tidy:
  if(test.parser.final_uri)
    raptor_free_uri(test.parser.final_uri);
  if(test.parser.rdf_parser)
    raptor_free_parser(test.parser.rdf_parser);
  raptor_free_www(www);
  return failed;
}

int
main(void)
{
  raptor_world* world = raptor_new_world();
  int failed = 1;

  if(!world)
    return 1;
  if(!raptor_world_open(world)) {
    failed = test_response(world, NULL, 0, 0);
    failed |= test_response(world, "application/n-triples", 0, 0);
    failed |= test_response(world, NULL, 1, 0);
    failed |= test_response(world, "application/n-triples", 1, 0);
    failed |= test_response(world, "application/n-triples", 0, 1);
  }
  raptor_free_world(world);
  return failed;
}
