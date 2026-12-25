/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue169.c - Consumer of the static library, linked with pkg-config flags.
 *
 * Built and run by issue169.cmake, not as a target of either build system.
 */

#include <stdio.h>

#include <raptor2.h>


int
main(void)
{
  raptor_world *world;
  int rc;

  world = raptor_new_world();
  if(!world)
    return 1;

  rc = raptor_world_open(world);
  if(rc)
    fprintf(stderr, "raptor_world_open() failed with %d\n", rc);

  raptor_free_world(world);

  return rc ? 1 : 0;
}
