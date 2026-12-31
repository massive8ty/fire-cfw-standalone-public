#ifndef SONICELL_MFX_H
#define SONICELL_MFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Four DT1 messages that assign all SonicCell Performance effects to PFM (source 0). */
#define SONICELL_EFFECT_TYPE_MESSAGE_MAX 14u
#define SONICELL_MFX_TYPE_MAX 65u
#define SONICELL_CHORUS_TYPE_MAX 3u
#define SONICELL_EFFECT_PARAM_COUNT 32u
/* Roland's MIDI implementation exposes MFX Parameter 1 through 32. */
#define SONICELL_EFFECT_PARAM_ADDRESS_COUNT 32u
#define SONICELL_MFX_OUTPUT_COUNT 3u
#define SONICELL_EFFECT_PARAM_BANKS 8u
#define SONICELL_EFFECT_PARAM_MIN (-20000)
#define SONICELL_EFFECT_PARAM_MAX 20000
#define SONICELL_EFFECT_PARAM_REQUEST_MAX 17u
#define SONICELL_EFFECT_PARAM_BULK_REQUEST_MAX 17u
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
bool sonicell_effect_param_response_decode(const uint8_t *message, size_t length, const uint8_t effect_types[SONICELL_SECTION_COUNT], unsigned *section, unsigned *parameter, int16_t *value);
unsigned sonicell_effect_param_mode_peer(unsigned effect_type,unsigned mode_parameter,int16_t mode_value);
bool sonicell_effect_param_is_active(unsigned effect_type,unsigned parameter,const int16_t values[SONICELL_EFFECT_PARAM_COUNT],uint32_t valid_mask);
uint32_t sonicell_effect_param_peer_refresh_mask(unsigned effect_type,
    const int16_t old_values[SONICELL_EFFECT_PARAM_COUNT],uint32_t old_valid_mask,
    const int16_t new_values[SONICELL_EFFECT_PARAM_COUNT],uint32_t new_valid_mask);
unsigned sonicell_effect_param_count(unsigned section, unsigned effect_type);
/* Build one complete effect-specific parameter DT1 block from semantic values.
   Every documented parameter must be present in valid_mask. */
size_t sonicell_effect_performance_block_build(uint8_t *out, size_t capacity, uint8_t device_id,
    unsigned section, unsigned effect_type, const uint8_t common[17],
    const int16_t values[SONICELL_EFFECT_PARAM_COUNT], uint32_t valid_mask);
size_t sonicell_effect_param_bulk_write_build(uint8_t *out, size_t capacity, uint8_t device_id,
    unsigned section, unsigned effect_type,
    const int16_t values[SONICELL_EFFECT_PARAM_COUNT], uint32_t valid_mask);
size_t sonicell_effect_param_bulk_request_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, unsigned effect_type);
bool sonicell_effect_param_bulk_response_parse(const uint8_t *message, size_t length, unsigned section, unsigned effect_type, int16_t values[SONICELL_EFFECT_PARAM_COUNT], uint32_t *valid_mask);
bool sonicell_effect_performance_block_parse(const uint8_t *message, size_t length, unsigned section, unsigned effect_type, int16_t values[SONICELL_EFFECT_PARAM_COUNT], uint32_t *valid_mask);
bool sonicell_mfx_output_address(unsigned section, unsigned parameter, uint8_t address[4]);
size_t sonicell_mfx_output_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, unsigned parameter, uint8_t value);
size_t sonicell_mfx_output_request_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, unsigned parameter);
bool sonicell_mfx_output_response_parse(const uint8_t *message, size_t length, unsigned *section, unsigned *parameter, uint8_t *value);


typedef enum {
    SONICELL_MFX_FMT_INTEGER = 0,
    SONICELL_MFX_FMT_DECIMAL
} sonicell_mfx_format_t;

typedef enum {
    SONICELL_MFX_UNIT_NONE = 0,
    SONICELL_MFX_UNIT_DB,
    SONICELL_MFX_UNIT_HZ,
    SONICELL_MFX_UNIT_MS,
    SONICELL_MFX_UNIT_DEG,
    SONICELL_MFX_UNIT_PERCENT,
    SONICELL_MFX_UNIT_BALANCE,
    SONICELL_MFX_UNIT_PAN
} sonicell_mfx_unit_t;

typedef struct {
    int16_t minimum;
    int16_t maximum;
    uint8_t step;
    uint8_t scale;
    uint8_t decimals : 2;
    uint8_t format : 1;
    uint8_t unit : 3;
    uint8_t discrete_id;
} sonicell_mfx_param_info_t;

/* Compact, shared Roland-native metadata. Numeric values are stored in the
   documented unit (or fixed-point scale); discrete_id selects a shared list. */
bool sonicell_mfx_param_info(unsigned effect_type, unsigned parameter, sonicell_mfx_param_info_t *info);
bool sonicell_effect_param_info(unsigned section, unsigned effect_type, unsigned parameter, sonicell_mfx_param_info_t *info);
uint8_t sonicell_effect_param_label_id(unsigned section, unsigned effect_type, unsigned parameter);
/* Convert a full metadata label to a readable OLED label of at most five characters. */
void sonicell_mfx_param_label_compact(const char *source, char out[6]);
bool sonicell_mfx_param_value_valid(const sonicell_mfx_param_info_t *info, int32_t raw);
bool sonicell_mfx_param_decode_wire(const sonicell_mfx_param_info_t *info, int32_t wire_value, int32_t *value);
bool sonicell_mfx_param_encode_wire(const sonicell_mfx_param_info_t *info, int32_t value, int32_t *wire_value);
bool sonicell_mfx_param_format(const sonicell_mfx_param_info_t *info, int32_t raw, char *out, size_t capacity);
int32_t sonicell_mfx_param_adjust(const sonicell_mfx_param_info_t *info, int32_t raw, int delta);
int sonicell_mfx_param_percent(const sonicell_mfx_param_info_t *info, int32_t raw);

size_t sonicell_mfx_sources_build(uint8_t *out, size_t capacity, uint8_t device_id);

#endif
