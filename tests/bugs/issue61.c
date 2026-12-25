/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue61.c - Raptor test for GitHub issue 61
 * Language-tagged literals are ordered by language tag first
 */

#include <stdio.h>
#include <string.h>

#include "raptor2.h"

#define EX "http://example.org/"
#define U(s) ((const unsigned char*)(s))

typedef struct {
  const char* value;
  const char* datatype;
  const char* language;
} literal_spec;

static raptor_term*
new_literal(raptor_world* world, const literal_spec* spec)
{
  raptor_uri* datatype = NULL;
  raptor_term* term;

  if(spec->datatype) {
    datatype = raptor_new_uri(world, U(spec->datatype));
    if(!datatype)
      return NULL;
  }
  term = raptor_new_term_from_literal(world, U(spec->value), datatype,
                                      spec->language ? U(spec->language) : NULL);
  if(datatype)
    raptor_free_uri(datatype);
  return term;
}

static const char*
describe(const literal_spec* spec, char* buffer, size_t size)
{
  if(spec->language)
    raptor_snprintf(buffer, size, "\"%s\"@%s", spec->value, spec->language);
  else if(spec->datatype)
    raptor_snprintf(buffer, size, "\"%s\"^^<%s>", spec->value, spec->datatype);
  else
    raptor_snprintf(buffer, size, "\"%s\"", spec->value);
  return buffer;
}

static int
compare_is(raptor_world* world, const literal_spec* first,
           const literal_spec* second, int expected)
{
  raptor_term* a = new_literal(world, first);
  raptor_term* b = new_literal(world, second);
  int d = a && b ? raptor_term_compare(a, b) : 0;
  int failed = 1;

  if(a && b && (d < 0 ? -1 : d > 0 ? 1 : 0) == expected &&
     raptor_term_equals(a, b) == (expected == 0))
    failed = 0;
  else {
    char left[160];
    char right[160];
    fprintf(stderr, "expected %s %s %s\n",
            describe(first, left, sizeof(left)),
            expected < 0 ? "before" : expected > 0 ? "after" : "equal to",
            describe(second, right, sizeof(right)));
  }
  if(a)
    raptor_free_term(a);
  if(b)
    raptor_free_term(b);
  return failed;
}

static int
check_compare(raptor_world* world)
{
  static const struct {
    literal_spec first;
    literal_spec second;
    int expected;
  } cases[] = {
    { { "z", NULL, NULL }, { "a", NULL, "en" }, -1 },
    { { "z", NULL, "en" }, { "a", NULL, "fr" }, -1 },
    { { "a", NULL, "en" }, { "b", NULL, "en" }, -1 },
    { { "a", NULL, "en" }, { "ab", NULL, "en" }, -1 },
    { { "b", NULL, "en" }, { "a", NULL, "fr" }, -1 },
    { { "x", "http://example.org/a", NULL },
      { "x", "http://example.org/b", NULL }, -1 },
    { { "x", NULL, NULL }, { "x", "http://example.org/a", NULL }, -1 },
    { { "a", "http://example.org/z", NULL },
      { "b", "http://example.org/a", NULL }, -1 },
    { { "z", "http://example.org/a", NULL }, { "a", NULL, "en" }, -1 },
    { { "x", NULL, "en" }, { "x", NULL, "fr" }, -1 },
    { { "x", NULL, "en" }, { "x", NULL, "en" }, 0 },
    { { "x", NULL, NULL }, { "x", NULL, NULL }, 0 }
  };
  int failures = 0;
  size_t i;

  for(i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    failures += compare_is(world, &cases[i].first, &cases[i].second,
                           cases[i].expected) +
                compare_is(world, &cases[i].second, &cases[i].first,
                           -cases[i].expected);
  return failures;
}

static int
check_case_insensitive_language(raptor_world* world)
{
  static const literal_spec upper_z = { "z", NULL, "EN" };
  static const literal_spec upper_x = { "x", NULL, "EN" };
  static const literal_spec lower_x = { "x", NULL, "en" };
  static const literal_spec lower_a = { "a", NULL, "en" };
  static const literal_spec fr_a = { "a", NULL, "fr" };
  raptor_term* z_upper = new_literal(world, &upper_z);
  raptor_term* x_upper = new_literal(world, &upper_x);
  raptor_term* x_lower = new_literal(world, &lower_x);
  raptor_term* a_lower = new_literal(world, &lower_a);
  raptor_term* a_fr = new_literal(world, &fr_a);
  int failed = 1;

  if(!z_upper || !x_upper || !x_lower || !a_lower || !a_fr)
    goto cleanup;
  /* Constructors normalize tags; force mixed case as a caller could. */
  memcpy(z_upper->value.literal.language, "EN", 3);
  memcpy(x_upper->value.literal.language, "EN", 3);
  if(!raptor_term_equals(x_upper, x_lower) ||
     raptor_term_compare(x_upper, x_lower) ||
     raptor_term_compare(x_lower, x_upper)) {
    fprintf(stderr, "language tags EN and en did not compare equal\n");
    goto cleanup;
  }
  if(raptor_term_compare(z_upper, a_fr) >= 0 ||
     raptor_term_compare(a_fr, z_upper) <= 0) {
    fprintf(stderr, "mixed-case tag EN did not sort before fr\n");
    goto cleanup;
  }
  if(raptor_term_compare(z_upper, a_lower) <= 0 ||
     raptor_term_compare(a_lower, z_upper) >= 0) {
    fprintf(stderr, "values of case-insensitive tag en did not sort lexically\n");
    goto cleanup;
  }
  failed = 0;

 cleanup:
  if(z_upper)
    raptor_free_term(z_upper);
  if(x_upper)
    raptor_free_term(x_upper);
  if(x_lower)
    raptor_free_term(x_lower);
  if(a_lower)
    raptor_free_term(a_lower);
  if(a_fr)
    raptor_free_term(a_fr);
  return failed;
}

typedef struct {
  char values[4][32];
  char tags[4][8];
  int count;
  int failed;
} serialized_labels;

static void
collect_statement(void* user_data, raptor_statement* statement)
{
  serialized_labels* labels = (serialized_labels*)user_data;
  raptor_term* object = statement->object;
  size_t length;

  if(labels->count >= 4 ||
     statement->subject->type != RAPTOR_TERM_TYPE_URI ||
     statement->predicate->type != RAPTOR_TERM_TYPE_URI ||
     object->type != RAPTOR_TERM_TYPE_LITERAL ||
     !object->value.literal.language ||
     strcmp((const char*)raptor_uri_as_string(statement->subject->value.uri),
            EX "greeting") ||
     strcmp((const char*)raptor_uri_as_string(statement->predicate->value.uri),
            EX "label")) {
    labels->failed = 1;
    return;
  }
  length = object->value.literal.string_len;
  if(length >= sizeof(labels->values[0]) ||
     strlen((const char*)object->value.literal.language) >= sizeof(labels->tags[0])) {
    labels->failed = 1;
    return;
  }
  memcpy(labels->values[labels->count], object->value.literal.string, length);
  labels->values[labels->count][length] = '\0';
  strcpy(labels->tags[labels->count],
         (const char*)object->value.literal.language);
  labels->count++;
}

static int
serialize_labels(raptor_world* world, const char* const values[3],
                 const char* const languages[3], char** output)
{
  raptor_serializer* serializer = raptor_new_serializer(world, "turtle");
  void* buffer = NULL;
  int rc = 1;
  int i;

  *output = NULL;
  if(!serializer)
    return 1;
  if(!raptor_serializer_start_to_string(serializer, NULL, &buffer, NULL)) {
    rc = 0;
    for(i = 0; i < 3 && !rc; i++) {
      raptor_statement st;
      raptor_statement_init(&st, world);
      st.subject = raptor_new_term_from_uri_string(world, U(EX "greeting"));
      st.predicate = raptor_new_term_from_uri_string(world, U(EX "label"));
      st.object = raptor_new_term_from_literal(world, U(values[i]), NULL,
                                               U(languages[i]));
      if(st.subject && st.predicate && st.object)
        rc = raptor_serializer_serialize_statement(serializer, &st);
      else
        rc = 1;
      raptor_statement_clear(&st);
    }
    if(!rc)
      rc = raptor_serializer_serialize_end(serializer);
  }
  if(!rc && buffer)
    *output = (char*)buffer;
  else if(buffer)
    raptor_free_memory(buffer);
  raptor_free_serializer(serializer);
  return rc;
}

static int
check_serialized(raptor_world* world, raptor_uri* base, const char* output,
                 const char* const expected_values[3],
                 const char* const expected_tags[3], const char* description)
{
  serialized_labels labels;
  raptor_parser* parser = raptor_new_parser(world, "turtle");
  int failed = 1;
  int i;

  memset(&labels, 0, sizeof(labels));
  if(!parser)
    return 1;
  raptor_parser_set_statement_handler(parser, &labels, collect_statement);
  if(!raptor_parser_parse_start(parser, base) &&
     !raptor_parser_parse_chunk(parser, (const unsigned char*)output,
                                strlen(output), 1) &&
     !raptor_parser_get_error_count(parser) && !labels.failed &&
     labels.count == 3) {
    failed = 0;
    for(i = 0; i < 3; i++) {
      if(strcmp(labels.values[i], expected_values[i]) ||
         strcmp(labels.tags[i], expected_tags[i]))
        failed = 1;
    }
  }
  if(failed)
    fprintf(stderr, "%s: unexpected serialized labels:\n%s\n",
            description, output);
  raptor_free_parser(parser);
  return failed;
}

static int
check_turtle_serialization(raptor_world* world, raptor_uri* base)
{
  static const char* const before_values[3] = { "apple", "banana", "cherry" };
  static const char* const after_values[3] = { "zucchini", "banana", "cherry" };
  static const char* const languages[3] = { "en", "fr", "en" };
  static const char* const before_order[3] = { "apple", "cherry", "banana" };
  static const char* const after_order[3] = { "cherry", "zucchini", "banana" };
  static const char* const tags[3] = { "en", "en", "fr" };
  char* before = NULL;
  char* after = NULL;
  int failures = 0;

  /* Editing apple to zucchini crosses banana@fr in the old byte order. */
  if(serialize_labels(world, before_values, languages, &before) ||
     serialize_labels(world, after_values, languages, &after)) {
    fprintf(stderr, "could not serialize language-tagged labels\n");
    failures++;
    goto cleanup;
  }
  failures += check_serialized(world, base, before, before_order, tags,
                               "before edit");
  failures += check_serialized(world, base, after, after_order, tags,
                               "after edit");
 cleanup:
  if(before)
    raptor_free_memory(before);
  if(after)
    raptor_free_memory(after);
  return failures;
}

int
main(void)
{
  raptor_world* world = raptor_new_world();
  raptor_uri* base = NULL;
  int failures;

  if(!world || raptor_world_open(world))
    return 1;
  failures = check_compare(world);
  failures += check_case_insensitive_language(world);
  if(raptor_world_is_parser_name(world, "turtle") &&
     raptor_world_is_serializer_name(world, "turtle")) {
    base = raptor_new_uri(world, U(EX));
    if(base)
      failures += check_turtle_serialization(world, base);
    else
      failures++;
  }
  if(base)
    raptor_free_uri(base);
  raptor_free_world(world);
  return failures;
}
