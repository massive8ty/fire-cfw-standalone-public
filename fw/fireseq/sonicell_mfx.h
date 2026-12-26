#ifndef SONICELL_MFX_H
#define SONICELL_MFX_H

#include <stddef.h>
#include <stdint.h>

/* Four DT1 messages that assign all SonicCell Performance effects to PFM (source 0). */
#define SONICELL_SOURCE_MESSAGES_MAX 56u

size_t sonicell_mfx_sources_build(uint8_t *out, size_t capacity, uint8_t device_id);

#endif
