#ifndef PROJECTS_NAME_SYSEX_H
#define PROJECTS_NAME_SYSEX_H

#include <stddef.h>
#include <stdint.h>

#define PROJECTS_NAME_SYSEX_MESSAGE_MAX 25u

/* Set the 12-character name in the SonicCell Temporary Performance Common area.
   This changes the temporary name only; it does not invoke Performance WRITE. */
size_t projects_name_sysex_build(uint8_t *out, size_t capacity,
                                 uint8_t device_id, const char *name);

#endif
