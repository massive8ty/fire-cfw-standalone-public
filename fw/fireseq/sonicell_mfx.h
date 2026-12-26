#ifndef SONICELL_MFX_H
#define SONICELL_MFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Four DT1 messages that assign all SonicCell Performance effects to PFM (source 0). */
#define SONICELL_SOURCE_MESSAGES_MAX 56u

typedef enum {
    SONICELL_SECTION_MFX1 = 0,
    SONICELL_SECTION_MFX2 = 1,
    SONICELL_SECTION_MFX3 = 2,
    SONICELL_SECTION_CHORUS = 3,
    SONICELL_SECTION_COUNT = 4
} sonicell_section_t;

/* Side buttons 1-3 select MFX1-3; side button 4 selects Performance Chorus. */
bool sonicell_section_select(uint8_t *selected, unsigned side_button);
sonicell_section_t sonicell_section_get(uint8_t selected);

size_t sonicell_mfx_sources_build(uint8_t *out, size_t capacity, uint8_t device_id);

#endif
