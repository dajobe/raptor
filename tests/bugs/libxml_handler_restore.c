/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * libxml_handler_restore.c - The libxml error handlers that a world
 * replaced are put back when worlds are freed, in whatever order that
 * is done, and never name a world that has been freed.
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>

#include <libxml/parser.h>
#include <libxml/xmlerror.h>

#include "raptor2.h"

#if LIBXML_VERSION >= 21200
typedef const xmlError *error_ptr;
#else
typedef xmlErrorPtr error_ptr;
#endif

#define MAX_WORLDS 4

/* No world, where the index of one is expected */
#define NO_WORLD (-1)

static const char *program = "libxml_handler_restore";


/* The handlers that the application had before any world was opened */
static int application_structured_data;
static int application_generic_data;
static int application_errors;

static void
application_structured(void *data, error_ptr error)
{
  (void)error;

  if(data == &application_structured_data)
    application_errors++;
}

static void
application_generic(void *data, const char *message, ...)
{
  (void)data;
  (void)message;
}

static void
set_application_handlers(void)
{
  xmlSetStructuredErrorFunc(&application_structured_data,
                            (xmlStructuredErrorFunc)application_structured);
  xmlSetGenericErrorFunc(&application_generic_data,
                         (xmlGenericErrorFunc)application_generic);
}


typedef struct {
  raptor_world *world;
  /* the address of the world, kept to compare with after it is freed */
  uintptr_t address;
  /* non-0 when the world saves and replaces that handler */
  int structured;
  int generic;
  /* when it was opened, counting from 1 */
  int opened;
  int messages;
} open_world;

static void
log_handler(void *data, raptor_log_message *message)
{
  open_world *ow = (open_world*)data;

  (void)message;

  ow->messages++;
}


/* Open world w of the worlds.  Returns non-0 on failure. */
static int
open_one(open_world *worlds, int count, int w, int structured, int generic,
         int opened)
{
  open_world *ow = &worlds[w];
  raptor_world *world = raptor_new_world();
  int i;

  if(!world)
    return 1;

  /* This program goes on using libxml when a world is gone */
  raptor_world_set_flag(world, RAPTOR_WORLD_FLAG_LIBXML_SKIP_CLEANUP, 1);
  raptor_world_set_flag(world, RAPTOR_WORLD_FLAG_LIBXML_STRUCTURED_ERROR_SAVE,
                        structured);
  raptor_world_set_flag(world, RAPTOR_WORLD_FLAG_LIBXML_GENERIC_ERROR_SAVE,
                        generic);
  if(raptor_world_open(world)) {
    raptor_free_world(world);
    return 1;
  }

  ow->world = world;
  ow->address = (uintptr_t)world;
  ow->structured = structured;
  ow->generic = generic;
  ow->opened = opened;
  ow->messages = 0;
  raptor_world_set_log_handler(world, ow, log_handler);

  /* A world can be given the address that a freed one had */
  for(i = 0; i < count; i++) {
    if(i != w && !worlds[i].world && worlds[i].address == ow->address)
      worlds[i].address = 0;
  }

  return 0;
}


static void
free_one(open_world *ow)
{
  raptor_free_world(ow->world);
  ow->world = NULL;
}


/* Have libxml report an error for a document with no error handler of
 * its own, which goes to the structured handler of the process. */
static void
raise_libxml_error(void)
{
  static const char doc[] = "<a><b></a>";
  xmlDocPtr xml;

  xml = xmlReadMemory(doc, (int)sizeof(doc) - 1, "restore.xml", NULL, 0);
  if(xml)
    xmlFreeDoc(xml);
}


/* The world that a handler should name: the one opened last of those
 * still open that replace the handler, or NO_WORLD for the handler of
 * the application. */
static int
newest_world(const open_world *worlds, int count, int structured)
{
  int newest = NO_WORLD;
  int i;

  for(i = 0; i < count; i++) {
    int replaces = structured ? worlds[i].structured : worlds[i].generic;

    if(!worlds[i].world || !replaces)
      continue;
    if(newest == NO_WORLD || worlds[i].opened > worlds[newest].opened)
      newest = i;
  }
  return newest;
}


/* Write "world N", or "the application" for NO_WORLD, to a buffer */
static void
owner_name(int w, char *buffer, size_t size)
{
  if(w == NO_WORLD)
    raptor_snprintf(buffer, size, "the application");
  else
    raptor_snprintf(buffer, size, "world %d", w);
}


/* Check the handlers of the process.  owner is the world that both
 * should name when that is not the newest one, or NO_WORLD.  Returns
 * the number of failures. */
static int
check_handlers(const char *label, const char *where, open_world *worlds,
               int count, int owner)
{
  int failures = 0;
  int i;
  int safe = 1;
  int s_world = (owner != NO_WORLD) ? owner : newest_world(worlds, count, 1);
  int g_world = (owner != NO_WORLD) ? owner : newest_world(worlds, count, 0);
  const void *s_expected;
  const void *g_expected;
#if LIBXML_VERSION >= 20704
  const void *s_context = xmlStructuredErrorContext;
#else
  /* both handlers had the same context before libxml 2.7.4 */
  const void *s_context = NULL;
#endif
  const void *g_context = xmlGenericErrorContext;
  char s_owner[32];
  char g_owner[32];

  owner_name(s_world, s_owner, sizeof(s_owner));
  owner_name(g_world, g_owner, sizeof(g_owner));

  /* No handler may name a world that is gone */
  for(i = 0; i < count; i++) {
    if(worlds[i].world || !worlds[i].address)
      continue;
    if((uintptr_t)s_context == worlds[i].address) {
      fprintf(stderr,
              "%s: %s, %s: the structured error handler names freed world %d\n",
              program, label, where, i);
      failures++;
      safe = 0;
    }
    if((uintptr_t)g_context == worlds[i].address) {
      fprintf(stderr,
              "%s: %s, %s: the generic error handler names freed world %d\n",
              program, label, where, i);
      failures++;
      safe = 0;
    }
  }

  s_expected = (s_world == NO_WORLD) ? (const void*)&application_structured_data
                                     : (const void*)worlds[s_world].world;
  g_expected = (g_world == NO_WORLD) ? (const void*)&application_generic_data
                                     : (const void*)worlds[g_world].world;

#if LIBXML_VERSION >= 20704
  if(s_context != s_expected) {
    fprintf(stderr,
            "%s: %s, %s: the structured error handler is not that of %s\n",
            program, label, where, s_owner);
    failures++;
  }
#endif
  if(g_context != g_expected) {
    fprintf(stderr,
            "%s: %s, %s: the generic error handler is not that of %s\n",
            program, label, where, g_owner);
    failures++;
  }

  if(s_world == NO_WORLD &&
     xmlStructuredError != (xmlStructuredErrorFunc)application_structured) {
    fprintf(stderr,
            "%s: %s, %s: the structured error function of the application was not put back\n",
            program, label, where);
    failures++;
  }
  if(g_world == NO_WORLD &&
     xmlGenericError != (xmlGenericErrorFunc)application_generic) {
    fprintf(stderr,
            "%s: %s, %s: the generic error function of the application was not put back\n",
            program, label, where);
    failures++;
  }

  /* Only raise an error when no handler names a freed world, since
   * that handler would then read the freed world. */
  if(safe) {
    int before[MAX_WORLDS];
    int application_before = application_errors;

    for(i = 0; i < count; i++)
      before[i] = worlds[i].messages;

    raise_libxml_error();

    for(i = 0; i < count; i++) {
      int got;

      if(!worlds[i].world)
        continue;
      got = worlds[i].messages - before[i];
      if((i == s_world) != (got > 0)) {
        fprintf(stderr,
                "%s: %s, %s: world %d was given %d messages for a libxml error meant for %s\n",
                program, label, where, i, got, s_owner);
        failures++;
      }
    }
    if((s_world == NO_WORLD) != (application_errors > application_before)) {
      fprintf(stderr,
              "%s: %s, %s: the application was given %d errors for a libxml error meant for %s\n",
              program, label, where, application_errors - application_before,
              s_owner);
      failures++;
    }
  }

  return failures;
}


typedef struct {
  /* non-0 to have the world save and replace that handler */
  int structured;
  int generic;
} world_flags;

typedef struct {
  const char *label;
  int count;
  world_flags flags[MAX_WORLDS];
  /* The world that the application opens with the handlers of libxml
   * kept as they were: it saves them before the world is opened and
   * puts them back afterwards.  NO_WORLD for none. */
  int kept_around;
} scenario;

static const scenario scenarios[] = {
  { "two worlds", 2,
    { { 1, 1 }, { 1, 1 } }, NO_WORLD },
  { "three worlds", 3,
    { { 1, 1 }, { 1, 1 }, { 1, 1 } }, NO_WORLD },
  { "three worlds, the second keeps the structured handler it found", 3,
    { { 1, 1 }, { 0, 1 }, { 1, 1 } }, NO_WORLD },
  { "three worlds, the second keeps the generic handler it found", 3,
    { { 1, 1 }, { 1, 0 }, { 1, 1 } }, NO_WORLD },
  { "three worlds, the first keeps both handlers it found", 3,
    { { 0, 0 }, { 1, 1 }, { 1, 1 } }, NO_WORLD },
  { "three worlds, the last keeps both handlers it found", 3,
    { { 1, 1 }, { 1, 1 }, { 0, 0 } }, NO_WORLD },
#if LIBXML_VERSION >= 20704
  { "two worlds, handlers kept around the opening of the second", 2,
    { { 1, 1 }, { 1, 1 } }, 1 },
  { "three worlds, handlers kept around the opening of the second", 3,
    { { 1, 1 }, { 1, 1 }, { 1, 1 } }, 1 },
  { "three worlds, handlers kept around the opening of the third", 3,
    { { 1, 1 }, { 1, 1 }, { 1, 1 } }, 2 },
#endif
  { NULL, 0, { { 0, 0 } }, NO_WORLD }
};

/* Every order of freeing two and three worlds */
static const int orders2[][MAX_WORLDS] = {
  { 0, 1 }, { 1, 0 }
};
static const int orders3[][MAX_WORLDS] = {
  { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 },
  { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 }
};


/* Open the worlds of a scenario, free them in the given order and check
 * the handlers after each.  Returns the number of failures, or -1 if a
 * world could not be opened. */
static int
run_scenario(const scenario *sc, const int *order)
{
  open_world worlds[MAX_WORLDS];
  char where[64];
  int failures = 0;
  int kept_owner = NO_WORLD;
  int i;

  memset(worlds, 0, sizeof(worlds));

  set_application_handlers();

  for(i = 0; i < sc->count; i++) {
#if LIBXML_VERSION >= 20704
    void *s_context = xmlStructuredErrorContext;
    xmlStructuredErrorFunc s_handler = xmlStructuredError;
    void *g_context = xmlGenericErrorContext;
    xmlGenericErrorFunc g_handler = xmlGenericError;
#endif

    if(open_one(worlds, sc->count, i, sc->flags[i].structured,
                sc->flags[i].generic, i + 1))
      break;

#if LIBXML_VERSION >= 20704
    if(i == sc->kept_around) {
      xmlSetStructuredErrorFunc(s_context, s_handler);
      xmlSetGenericErrorFunc(g_context, g_handler);
    }
#endif
  }

  if(i < sc->count) {
    fprintf(stderr, "%s: %s: could not open world %d\n", program, sc->label,
            i);
    failures = -1;
  }

  /* When the last world was opened with the handlers kept, they are
   * those of the world before it for as long as that one is open. */
  if(sc->kept_around == sc->count - 1)
    kept_owner = sc->kept_around - 1;

  if(!failures)
    failures += check_handlers(sc->label, "with every world open", worlds,
                               sc->count, kept_owner);

  for(i = 0; i < sc->count; i++) {
    int w = order[i];

    if(!worlds[w].world)
      continue;
    free_one(&worlds[w]);
    if(w == kept_owner)
      kept_owner = NO_WORLD;
    if(failures >= 0) {
      if(sc->count == 2)
        raptor_snprintf(where, sizeof(where),
                        "freed in order %d %d, after %d", order[0], order[1],
                        i + 1);
      else
        raptor_snprintf(where, sizeof(where),
                        "freed in order %d %d %d, after %d", order[0],
                        order[1], order[2], i + 1);
      failures += check_handlers(sc->label, where, worlds, sc->count,
                                 kept_owner);
    }
  }

  xmlSetStructuredErrorFunc(NULL, NULL);
  xmlSetGenericErrorFunc(NULL, NULL);

  return failures;
}


#define WALK_STEPS 1000
#define WALK_MAX_FAILURES 10

/* Open and free worlds in an order made from a fixed seed, with worlds
 * opened after others were freed, and check the handlers after each
 * step.  Returns the number of failures, or -1 if a world could not be
 * opened. */
static int
run_walk(void)
{
  static const char label[] = "worlds opened and freed in turn";
  open_world worlds[MAX_WORLDS];
  char where[64];
  unsigned long seed = 20100108UL;
  int failures = 0;
  int opened = 0;
  int step;
  int i;

  memset(worlds, 0, sizeof(worlds));

  set_application_handlers();

  for(step = 0; step < WALK_STEPS && failures < WALK_MAX_FAILURES; step++) {
    unsigned int r;
    int w;

    seed = (seed * 1103515245UL + 12345UL) & 0xffffffffUL;
    r = (unsigned int)((seed >> 16) & 0x7fffU);
    w = (int)(r % MAX_WORLDS);

    if(worlds[w].world) {
      free_one(&worlds[w]);
    } else {
      /* three in four of the worlds replace each handler */
      int structured = ((r >> 4) & 3U) != 0;
      int generic = ((r >> 6) & 3U) != 0;

      if(open_one(worlds, MAX_WORLDS, w, structured, generic, ++opened)) {
        fprintf(stderr, "%s: %s: could not open a world at step %d\n",
                program, label, step);
        failures = -1;
        break;
      }
    }

    raptor_snprintf(where, sizeof(where), "step %d", step);
    failures += check_handlers(label, where, worlds, MAX_WORLDS, NO_WORLD);
  }

  for(i = 0; i < MAX_WORLDS; i++) {
    if(!worlds[i].world)
      continue;
    free_one(&worlds[i]);
    if(failures >= 0 && failures < WALK_MAX_FAILURES) {
      raptor_snprintf(where, sizeof(where), "at the end, world %d freed", i);
      failures += check_handlers(label, where, worlds, MAX_WORLDS, NO_WORLD);
    }
  }

  xmlSetStructuredErrorFunc(NULL, NULL);
  xmlSetGenericErrorFunc(NULL, NULL);

  return failures;
}


int
main(void)
{
  int failures = 0;
  int runs = 0;
  int rc;
  int s;

  xmlInitParser();

  for(s = 0; scenarios[s].label; s++) {
    const scenario *sc = &scenarios[s];
    int count = (sc->count == 2) ? 2 : 6;
    int o;

    for(o = 0; o < count; o++) {
      const int *order = (sc->count == 2) ? orders2[o] : orders3[o];

      rc = run_scenario(sc, order);
      if(rc < 0)
        return 1;
      failures += rc;
      runs++;
    }
  }

  rc = run_walk();
  if(rc < 0)
    return 1;
  failures += rc;
  runs++;

  xmlCleanupParser();

  if(failures) {
    fprintf(stderr, "%s: %d failures in %d runs\n", program, failures, runs);
    return 1;
  }

  return 0;
}
