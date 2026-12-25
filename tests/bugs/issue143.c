/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue143.c - RDF/XML Unicode NFC warnings, fatal errors, and literal preservation.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>
#include "raptor2.h"

#define RDF_NS "http://www.w3.org/1999/02/22-rdf-syntax-ns#"
#define EX_NS "http://example.org/ns/"
#define BASE_URI "http://example.org/base"
#define U(s) ((const unsigned char*)(s))

/* U+0075 U+0308: canonically decomposes from U+00FC (not NFC). */
#define DECOMPOSED "u\xcc\x88"
/* U+0071 U+0308: combining sequence with no precomposed form (NFC). */
#define NORMALIZED "q\xcc\x88"

#ifdef RAPTOR_NFC_ICU
#define HAVE_ICU_NFC 1
#else
#define HAVE_ICU_NFC 0
#endif

typedef struct {
  raptor_parser *parser;
  int warnings;
  int errors;
  int fatals;
  int nfc_messages;
  int bad_counts;
  int missing_locator;
  int statements;
  char last_predicate[128];
  char last_literal[64];
  size_t last_literal_len;
  char last_datatype[128];
} nfc_state;

/* Deliberately does NOT call raptor_parser_parse_abort() so fatal NFC
 * failures must propagate from the parser itself. */
static void
nfc_log_handler(void *data, raptor_log_message *message)
{
  nfc_state *state = (nfc_state*)data;

  if(!message->locator || message->locator->line < 1)
    state->missing_locator++;

  if(message->text && strstr(message->text, "not in Unicode Normal Form C"))
    state->nfc_messages++;

  switch(message->level) {
    case RAPTOR_LOG_LEVEL_WARN:
      state->warnings++;
      if(raptor_parser_get_warning_count(state->parser) != state->warnings)
        state->bad_counts++;
      break;
    case RAPTOR_LOG_LEVEL_ERROR:
      state->errors++;
      if(raptor_parser_get_error_count(state->parser) !=
         state->errors + state->fatals)
        state->bad_counts++;
      break;
    case RAPTOR_LOG_LEVEL_FATAL:
      state->fatals++;
      if(raptor_parser_get_error_count(state->parser) !=
         state->errors + state->fatals)
        state->bad_counts++;
      break;
    case RAPTOR_LOG_LEVEL_NONE:
    case RAPTOR_LOG_LEVEL_TRACE:
    case RAPTOR_LOG_LEVEL_DEBUG:
    case RAPTOR_LOG_LEVEL_INFO:
      break;
  }
}

static void
nfc_statement_handler(void *data, raptor_statement *statement)
{
  nfc_state *state = (nfc_state*)data;

  state->statements++;
  state->last_predicate[0] = '\0';
  state->last_literal[0] = '\0';
  state->last_literal_len = 0;
  state->last_datatype[0] = '\0';

  if(statement->predicate &&
     statement->predicate->type == RAPTOR_TERM_TYPE_URI) {
    const char *uri = (const char*)raptor_uri_as_string(
      statement->predicate->value.uri);
    if(uri)
      raptor_snprintf(state->last_predicate, sizeof(state->last_predicate),
                      "%s", uri);
  }

  if(statement->object &&
     statement->object->type == RAPTOR_TERM_TYPE_LITERAL) {
    const unsigned char *s = statement->object->value.literal.string;
    size_t len = statement->object->value.literal.string_len;
    if(s && len < sizeof(state->last_literal)) {
      memcpy(state->last_literal, s, len);
      state->last_literal[len] = '\0';
      state->last_literal_len = len;
    }
    if(statement->object->value.literal.datatype) {
      const char *dt = (const char*)raptor_uri_as_string(
        statement->object->value.literal.datatype);
      if(dt)
        raptor_snprintf(state->last_datatype, sizeof(state->last_datatype),
                        "%s", dt);
    }
  }
}

typedef struct {
  const char *name;
  const char *doc;
  int decomposed;
  const char *expected_predicate;
  const char *expected_literal;
  const char *expected_datatype;
} nfc_case;

static const nfc_case cases[] = {
  {
    "property attribute (decomposed)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\" xmlns:ex=\"" EX_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\" ex:blah=\"" DECOMPOSED "\"/>"
    "</rdf:RDF>",
    1, EX_NS "blah", DECOMPOSED, ""
  },
  {
    "property attribute (normalized)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\" xmlns:ex=\"" EX_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\" ex:blah=\"" NORMALIZED "\"/>"
    "</rdf:RDF>",
    0, EX_NS "blah", NORMALIZED, ""
  },
  {
    "rdf:value property attribute (decomposed)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\" rdf:value=\"" DECOMPOSED "\"/>"
    "</rdf:RDF>",
    1, RDF_NS "value", DECOMPOSED, ""
  },
  {
    "rdf:value property attribute (normalized)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\" rdf:value=\"" NORMALIZED "\"/>"
    "</rdf:RDF>",
    0, RDF_NS "value", NORMALIZED, ""
  },
  {
    "property element literal (decomposed)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\" xmlns:ex=\"" EX_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\">"
    "<ex:blah>" DECOMPOSED "</ex:blah>"
    "</rdf:Description></rdf:RDF>",
    1, EX_NS "blah", DECOMPOSED, ""
  },
  {
    "property element literal (normalized)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\" xmlns:ex=\"" EX_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\">"
    "<ex:blah>" NORMALIZED "</ex:blah>"
    "</rdf:Description></rdf:RDF>",
    0, EX_NS "blah", NORMALIZED, ""
  },
  {
    "parseType Literal (decomposed)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\" xmlns:ex=\"" EX_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\">"
    "<ex:blah rdf:parseType=\"Literal\">" DECOMPOSED "</ex:blah>"
    "</rdf:Description></rdf:RDF>",
    1, EX_NS "blah", DECOMPOSED, RDF_NS "XMLLiteral"
  },
  {
    "parseType Literal (normalized)",
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\" xmlns:ex=\"" EX_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\">"
    "<ex:blah rdf:parseType=\"Literal\">" NORMALIZED "</ex:blah>"
    "</rdf:Description></rdf:RDF>",
    0, EX_NS "blah", NORMALIZED, RDF_NS "XMLLiteral"
  }
};

static int
run_case(raptor_world *world, raptor_parser *parser, raptor_uri *base_uri,
         const nfc_case *tc, int fatal)
{
  nfc_state state;
  int rc;
  int expect_diag = HAVE_ICU_NFC && tc->decomposed;
  int expect_fail = expect_diag && fatal;
  int expect_warnings = (expect_diag && !fatal) ? 1 : 0;
  int expect_errors = expect_fail ? 1 : 0;
  int expect_statements = expect_fail ? 0 : 1;
  size_t expected_len = strlen(tc->expected_literal);
  int failed = 0;

  memset(&state, 0, sizeof(state));
  state.parser = parser;

  raptor_world_set_log_handler(world, &state, nfc_log_handler);
  raptor_parser_set_statement_handler(parser, &state, nfc_statement_handler);
  if(raptor_parser_set_option(parser, RAPTOR_OPTION_NON_NFC_FATAL, NULL, fatal)) {
    fprintf(stderr, "%s: failed to set RAPTOR_OPTION_NON_NFC_FATAL=%d\n",
            tc->name, fatal);
    return 1;
  }

  if(raptor_parser_parse_start(parser, base_uri)) {
    fprintf(stderr, "%s (fatal=%d): parse_start failed\n", tc->name, fatal);
    return 1;
  }

  rc = raptor_parser_parse_chunk(parser, U(tc->doc), strlen(tc->doc), 1);

  if((rc != 0) != expect_fail) {
    fprintf(stderr, "%s (fatal=%d): parse returned %d, expected %s\n",
            tc->name, fatal, rc, expect_fail ? "non-zero" : "0");
    failed = 1;
  }
  if(raptor_parser_get_warning_count(parser) != expect_warnings ||
     raptor_parser_get_error_count(parser) != expect_errors ||
     state.warnings != expect_warnings ||
     state.errors != expect_errors ||
     state.fatals != 0 ||
     state.nfc_messages != (expect_diag ? 1 : 0) ||
     state.bad_counts != 0 ||
     state.missing_locator != 0) {
    fprintf(stderr,
            "%s (fatal=%d): diagnostics mismatch: parser=(w:%d e:%d) "
            "handler=(w:%d e:%d f:%d nfc:%d bad:%d noloc:%d), "
            "expected w:%d e:%d\n",
            tc->name, fatal,
            raptor_parser_get_warning_count(parser),
            raptor_parser_get_error_count(parser),
            state.warnings, state.errors, state.fatals, state.nfc_messages,
            state.bad_counts, state.missing_locator,
            expect_warnings, expect_errors);
    failed = 1;
  }
  if(state.statements != expect_statements) {
    fprintf(stderr, "%s (fatal=%d): got %d statements, expected %d\n",
            tc->name, fatal, state.statements, expect_statements);
    failed = 1;
  }
  if(expect_statements == 1) {
    if(strcmp(state.last_predicate, tc->expected_predicate) != 0 ||
       state.last_literal_len != expected_len ||
       memcmp(state.last_literal, tc->expected_literal, expected_len) != 0 ||
       strcmp(state.last_datatype, tc->expected_datatype) != 0) {
      fprintf(stderr,
              "%s (fatal=%d): literal mismatch: pred='%s' len=%lu dt='%s'\n",
              tc->name, fatal, state.last_predicate,
              (unsigned long)state.last_literal_len, state.last_datatype);
      failed = 1;
    }
  }

  return failed;
}

static int
run_combined_attributes(raptor_world *world, raptor_parser *parser,
                        raptor_uri *base_uri, int fatal)
{
  static const char doc[] =
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
    "<rdf:RDF xmlns:rdf=\"" RDF_NS "\" xmlns:ex=\"" EX_NS "\">"
    "<rdf:Description rdf:about=\"http://example.org/node0\" "
    "ex:blah=\"" DECOMPOSED "\" rdf:value=\"" DECOMPOSED "\">"
    "<ex:after>ok</ex:after>"
    "</rdf:Description></rdf:RDF>";
  nfc_state state;
  int rc;
  int expect_fail = HAVE_ICU_NFC && fatal;
  int expect_warnings = (HAVE_ICU_NFC && !fatal) ? 2 : 0;
  int expect_errors = expect_fail ? 1 : 0;
  int expect_statements = expect_fail ? 0 : 3;
  int failed = 0;

  memset(&state, 0, sizeof(state));
  state.parser = parser;

  raptor_world_set_log_handler(world, &state, nfc_log_handler);
  raptor_parser_set_statement_handler(parser, &state, nfc_statement_handler);
  if(raptor_parser_set_option(parser, RAPTOR_OPTION_NON_NFC_FATAL, NULL, fatal) ||
     raptor_parser_parse_start(parser, base_uri))
    return 1;

  rc = raptor_parser_parse_chunk(parser, U(doc), strlen(doc), 1);

  if((rc != 0) != expect_fail ||
     raptor_parser_get_warning_count(parser) != expect_warnings ||
     raptor_parser_get_error_count(parser) != expect_errors ||
     state.statements != expect_statements ||
     state.bad_counts != 0) {
    fprintf(stderr,
            "combined attributes (fatal=%d): rc=%d w=%d e=%d st=%d "
            "(expected fail=%d w=%d e=%d st=%d)\n",
            fatal, rc,
            raptor_parser_get_warning_count(parser),
            raptor_parser_get_error_count(parser),
            state.statements,
            expect_fail, expect_warnings, expect_errors, expect_statements);
    failed = 1;
  }

  return failed;
}

int
main(void)
{
  raptor_world *world;
  raptor_parser *parser = NULL;
  raptor_uri *base_uri = NULL;
  size_t i;
  int failed = 0;

  world = raptor_new_world();
  if(!world || raptor_world_open(world)) {
    if(world)
      raptor_free_world(world);
    return 1;
  }

  if(!raptor_world_is_parser_name(world, "rdfxml")) {
    raptor_free_world(world);
    return 0;
  }

  parser = raptor_new_parser(world, "rdfxml");
  base_uri = raptor_new_uri(world, U(BASE_URI));
  if(!parser || !base_uri) {
    failed = 1;
    goto tidy;
  }

  for(i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    failed |= run_case(world, parser, base_uri, &cases[i], 0);
    failed |= run_case(world, parser, base_uri, &cases[i], 1);
  }

  failed |= run_combined_attributes(world, parser, base_uri, 0);
  failed |= run_combined_attributes(world, parser, base_uri, 1);

  /* Reusing the parser after a fatal NFC failure must reset cleanly. */
  failed |= run_case(world, parser, base_uri, &cases[1], 1);

  tidy:
  raptor_world_set_log_handler(world, NULL, NULL);
  if(base_uri)
    raptor_free_uri(base_uri);
  if(parser)
    raptor_free_parser(parser);
  raptor_free_world(world);
  return failed;
}
