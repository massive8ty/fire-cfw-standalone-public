#ifndef SONICELL_MFX_H
#define SONICELL_MFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Four DT1 messages that assign all SonicCell Performance effects to PFM (source 0). */
#define SONICELL_EFFECT_TYPE_MESSAGE_MAX 14u
#define SONICELL_MFX_TYPE_MAX 78u
#define SONICELL_CHORUS_TYPE_MAX 3u
#define SONICELL_EFFECT_PARAM_COUNT 16u
#define SONICELL_EFFECT_PARAM_BANKS 4u
#define SONICELL_EFFECT_PARAM_MIN (-20000)
#define SONICELL_EFFECT_PARAM_MAX 20000
#define SONICELL_EFFECT_PARAM_REQUEST_MAX 17u
#define SONICELL_EFFECT_PARAM_MESSAGE_MAX 17u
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
size_t sonicell_effect_type_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, uint8_t type);
size_t sonicell_effect_type_request_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section);
bool sonicell_effect_type_response_parse(const uint8_t *message, size_t length, unsigned *section, uint8_t *type);
size_t sonicell_effect_type_turn(uint8_t types[SONICELL_SECTION_COUNT], unsigned section, int delta, uint8_t *out, size_t capacity, uint8_t device_id);

bool sonicell_effect_param_address(unsigned section, unsigned parameter, uint8_t address[4]);
size_t sonicell_effect_param_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, unsigned parameter, int32_t value);
size_t sonicell_effect_param_request_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, unsigned parameter);
bool sonicell_effect_param_response_parse(const uint8_t *message, size_t length, unsigned *section, unsigned *parameter, int32_t *value);

size_t sonicell_mfx_sources_build(uint8_t *out, size_t capacity, uint8_t device_id);

#endif
