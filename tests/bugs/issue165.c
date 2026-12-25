/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue165.c - Raptor test for GitHub issue 165
 * A parser or serializer factory whose description fails validation is
 * freed twice
 *
 * Registering a parser or serializer factory that fails validation or whose
 * registration callback fails must clean up the factory once without leaving
 * it in the world's factory sequence.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>

/* Raptor includes */
#include "raptor2.h"
#include "raptor_internal.h"


static const char* const invalid_factory_names[2] = {
  "issue165-no-label",
  NULL
};

static int serializer_finish_calls = 0;
static int parser_finish_calls = 0;

typedef struct {
  raptor_world *world;
  int errors;
  int lookup_found;
} log_state;


static void
issue165_log_handler(void *user_data, raptor_log_message *message)
{
  log_state *state = (log_state*)user_data;

  if(message->level >= RAPTOR_LOG_LEVEL_ERROR)
    state->errors++;

  /* Exercise factory lookup from inside the error callback to ensure no
   * half-registered factory with a NULL names array is visible in either
   * sequence while validation errors are being logged. */
  if(raptor_world_is_parser_name(state->world, "issue165-missing") ||
     raptor_world_is_serializer_name(state->world, "issue165-missing"))
    state->lookup_found++;
}


static void
issue165_serializer_finish_factory(raptor_serializer_factory *factory)
{
  (void)factory;
  serializer_finish_calls++;
}


static void
issue165_parser_finish_factory(raptor_parser_factory *factory)
{
  (void)factory;
  parser_finish_calls++;
}


static int
bad_serializer_no_label(raptor_serializer_factory *factory)
{
  factory->desc.names = invalid_factory_names;
  factory->desc.label = NULL;
  factory->finish_factory = issue165_serializer_finish_factory;
  return 0;
}


static int
bad_serializer_no_names(raptor_serializer_factory *factory)
{
  factory->desc.names = NULL;
  factory->desc.label = "Issue 165 Missing Names";
  factory->finish_factory = issue165_serializer_finish_factory;
  return 0;
}


static int
failing_serializer_factory(raptor_serializer_factory *factory)
{
  factory->desc.names = NULL;
  factory->finish_factory = issue165_serializer_finish_factory;
  return 1;
}


static int
bad_parser_no_label(raptor_parser_factory *factory)
{
  factory->desc.names = invalid_factory_names;
  factory->desc.label = NULL;
  factory->finish_factory = issue165_parser_finish_factory;
  return 0;
}


static int
bad_parser_no_names(raptor_parser_factory *factory)
{
  factory->desc.names = NULL;
  factory->desc.label = "Issue 165 Missing Names";
  factory->finish_factory = issue165_parser_finish_factory;
  return 0;
}


static int
failing_parser_factory(raptor_parser_factory *factory)
{
  factory->desc.names = NULL;
  factory->finish_factory = issue165_parser_finish_factory;
  return 1;
}


static int
check_int(const char *program, const char *what, int got, int expected)
{
  if(got == expected)
    return 0;
  fprintf(stderr, "%s: %s was %d, expected %d\n", program, what, got, expected);
  return 1;
}


int
main(int argc, const char **argv)
{
  const char *program = raptor_basename(argv[0]);
  raptor_world *world = NULL;
  log_state state;
  int serializers_count;
  int parsers_count;
  int failures = 0;

  (void)argc;

  world = raptor_new_world();
  if(!world) {
    fprintf(stderr, "%s: raptor_new_world() failed\n", program);
    return 1;
  }

  state.world = world;
  state.errors = 0;
  state.lookup_found = 0;
  raptor_world_set_log_handler(world, &state, issue165_log_handler);

  if(raptor_world_open(world)) {
    fprintf(stderr, "%s: raptor_world_open() failed\n", program);
    raptor_free_world(world);
    return 1;
  }

  serializers_count = raptor_world_get_serializers_count(world);
  parsers_count = raptor_world_get_parsers_count(world);

  /* Serializer: missing label */
  if(raptor_serializer_register_factory(world, bad_serializer_no_label)) {
    fprintf(stderr, "%s: bad_serializer_no_label unexpectedly succeeded\n",
            program);
    failures++;
  }
  failures += check_int(program, "errors after bad_serializer_no_label",
                        state.errors, 1);
  failures += check_int(program, "serializer finish calls (no label)",
                        serializer_finish_calls, 1);
  failures += check_int(program, "serializers count (no label)",
                        raptor_world_get_serializers_count(world),
                        serializers_count);
  failures += check_int(program, "is_serializer_name(issue165-no-label)",
                        raptor_world_is_serializer_name(world,
                                                        "issue165-no-label"),
                        0);

  /* Serializer: NULL names */
  if(raptor_serializer_register_factory(world, bad_serializer_no_names)) {
    fprintf(stderr, "%s: bad_serializer_no_names unexpectedly succeeded\n",
            program);
    failures++;
  }
  failures += check_int(program, "errors after bad_serializer_no_names",
                        state.errors, 2);
  failures += check_int(program, "serializer finish calls (no names)",
                        serializer_finish_calls, 2);
  failures += check_int(program, "serializers count (no names)",
                        raptor_world_get_serializers_count(world),
                        serializers_count);
  failures += check_int(program, "is_serializer_name(issue165-missing)",
                        raptor_world_is_serializer_name(world,
                                                        "issue165-missing"),
                        0);

  /* Serializer: callback returns non-0 */
  if(raptor_serializer_register_factory(world, failing_serializer_factory)) {
    fprintf(stderr, "%s: failing_serializer_factory unexpectedly succeeded\n",
            program);
    failures++;
  }
  failures += check_int(program, "serializer finish calls (callback failure)",
                        serializer_finish_calls, 3);
  failures += check_int(program, "serializers count (callback failure)",
                        raptor_world_get_serializers_count(world),
                        serializers_count);
  failures += check_int(program, "is_serializer_name after callback failure",
                        raptor_world_is_serializer_name(world,
                                                        "issue165-missing"),
                        0);

  /* Parser: missing label */
  if(raptor_world_register_parser_factory(world, bad_parser_no_label)) {
    fprintf(stderr, "%s: bad_parser_no_label unexpectedly succeeded\n",
            program);
    failures++;
  }
  failures += check_int(program, "errors after bad_parser_no_label",
                        state.errors, 3);
  failures += check_int(program, "parser finish calls (no label)",
                        parser_finish_calls, 1);
  failures += check_int(program, "parsers count (no label)",
                        raptor_world_get_parsers_count(world),
                        parsers_count);
  failures += check_int(program, "is_parser_name(issue165-no-label)",
                        raptor_world_is_parser_name(world,
                                                    "issue165-no-label"),
                        0);

  /* Parser: NULL names */
  if(raptor_world_register_parser_factory(world, bad_parser_no_names)) {
    fprintf(stderr, "%s: bad_parser_no_names unexpectedly succeeded\n",
            program);
    failures++;
  }
  failures += check_int(program, "errors after bad_parser_no_names",
                        state.errors, 4);
  failures += check_int(program, "parser finish calls (no names)",
                        parser_finish_calls, 2);
  failures += check_int(program, "parsers count (no names)",
                        raptor_world_get_parsers_count(world),
                        parsers_count);
  failures += check_int(program, "is_parser_name(issue165-missing)",
                        raptor_world_is_parser_name(world,
                                                    "issue165-missing"),
                        0);

  /* Parser: callback returns non-0 */
  if(raptor_world_register_parser_factory(world, failing_parser_factory)) {
    fprintf(stderr, "%s: failing_parser_factory unexpectedly succeeded\n",
            program);
    failures++;
  }
  failures += check_int(program, "parser finish calls (callback failure)",
                        parser_finish_calls, 3);
  failures += check_int(program, "parsers count (callback failure)",
                        raptor_world_get_parsers_count(world),
                        parsers_count);
  failures += check_int(program, "is_parser_name after callback failure",
                        raptor_world_is_parser_name(world,
                                                    "issue165-missing"),
                        0);

  failures += check_int(program, "unexpected lookup match in log handler",
                        state.lookup_found, 0);

  raptor_free_world(world);

  /* Destroying the world must not free any failed factory a second time */
  failures += check_int(program, "serializer finish calls after free_world",
                        serializer_finish_calls, 3);
  failures += check_int(program, "parser finish calls after free_world",
                        parser_finish_calls, 3);

  return failures;
}
