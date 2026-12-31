#ifndef SONICELL_MFX_H
#define SONICELL_MFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* SonicCell Performance effect selectors. */
#define SONICELL_EFFECT_TYPE_MESSAGE_MAX 14u
#define SONICELL_MFX_TYPE_MAX 65u
#define SONICELL_CHORUS_TYPE_MAX 3u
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

uint8_t sonicell_effect_type_get(const uint8_t types[SONICELL_SECTION_COUNT], unsigned section);
size_t sonicell_effect_type_build(uint8_t *out, size_t capacity, uint8_t device_id,
    unsigned section, uint8_t type);
size_t sonicell_effect_type_request_build(uint8_t *out, size_t capacity,
    uint8_t device_id, unsigned section);
bool sonicell_effect_type_response_parse(const uint8_t *message, size_t length,
    unsigned *section, uint8_t *type);
size_t sonicell_effect_type_turn(uint8_t types[SONICELL_SECTION_COUNT],
    unsigned section, int delta, uint8_t *out, size_t capacity, uint8_t device_id);

/* Assign all Performance effects to the Performance source. */
size_t sonicell_mfx_sources_build(uint8_t *out, size_t capacity, uint8_t device_id);

#endif
