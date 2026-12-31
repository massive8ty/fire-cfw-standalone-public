#include "sonicell_mfx.h"
#include "roland_sysex.h"
#include <string.h>

bool sonicell_section_select(uint8_t *selected, unsigned side_button)
{
    if (!selected || side_button >= SONICELL_SECTION_COUNT) return false;
    *selected = (uint8_t)side_button;
    return true;
}

sonicell_section_t sonicell_section_get(uint8_t selected)
{
    return selected < SONICELL_SECTION_COUNT ? (sonicell_section_t)selected : SONICELL_SECTION_MFX1;
}



uint8_t sonicell_effect_type_get(const uint8_t types[SONICELL_SECTION_COUNT], unsigned section)
{
    if (!types || section >= SONICELL_SECTION_COUNT) return 0u;
    if (types[section] > (section == SONICELL_SECTION_CHORUS ? SONICELL_CHORUS_TYPE_MAX : SONICELL_MFX_TYPE_MAX)) return 0u;
    return types[section];
}

size_t sonicell_effect_type_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, uint8_t type)
{
    static const uint8_t addresses[SONICELL_SECTION_COUNT][4] = {
        {0x10, 0x00, 0x02, 0x00}, {0x10, 0x00, 0x08, 0x00},
        {0x10, 0x00, 0x0a, 0x00}, {0x10, 0x00, 0x04, 0x00}
    };
    uint8_t max_type;
    if (section >= SONICELL_SECTION_COUNT) return 0u;
    max_type = section == SONICELL_SECTION_CHORUS ? SONICELL_CHORUS_TYPE_MAX : SONICELL_MFX_TYPE_MAX;
    if (type > max_type) return 0u;
    return sonicell_dt1_build(out, capacity, device_id, addresses[section], &type, 1u);
}


size_t sonicell_effect_type_turn(uint8_t types[SONICELL_SECTION_COUNT], unsigned section, int delta,
                                 uint8_t *out, size_t capacity, uint8_t device_id)
{
    int max_type, next;
    size_t n;
    if (!types || section >= SONICELL_SECTION_COUNT) return 0u;
    max_type = section == SONICELL_SECTION_CHORUS ? (int)SONICELL_CHORUS_TYPE_MAX : (int)SONICELL_MFX_TYPE_MAX;
    if (types[section] > (uint8_t)max_type) types[section] = 0u;
    next = ((int)types[section] + (delta % (max_type + 1)) + (max_type + 1)) % (max_type + 1);
    n = sonicell_effect_type_build(out, capacity, device_id, section, (uint8_t)next);
    if (n) types[section] = (uint8_t)next;
    return n;
}

size_t sonicell_mfx_output_build(uint8_t *out, size_t capacity, uint8_t device_id,
                                 unsigned section, sonicell_mfx_output_param_t param,
                                 uint8_t value)
{
    static const uint8_t base[3][4] = {
        {0x10u, 0x00u, 0x02u, 0x00u}, /* Performance Common MFX1 */
        {0x10u, 0x00u, 0x08u, 0x00u}, /* Performance Common MFX2 */
        {0x10u, 0x00u, 0x0au, 0x00u}  /* Performance Common MFX3 */
    };
    uint8_t address[4];
    if (section >= 3u || param < SONICELL_MFX_OUTPUT_LEVEL ||
        param > SONICELL_MFX_REVERB_SEND || value > 127u) return 0u;
    memcpy(address, base[section], sizeof address);
    address[3] = (uint8_t)(0x01u + (unsigned)param);
    return sonicell_dt1_build(out, capacity, device_id, address, &value, 1u);
}

size_t sonicell_chorus_delay_note_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned parameter, uint8_t note_index)
{
    static const uint8_t addresses[3][4] = {
        {0x10u, 0x00u, 0x04u, 0x0cu}, /* LEFT */
        {0x10u, 0x00u, 0x04u, 0x24u}, /* CENTR */
        {0x10u, 0x00u, 0x04u, 0x18u}  /* RIGHT */
    };
    uint8_t data[4] = {0x08u, 0x00u, (uint8_t)(note_index >> 4), (uint8_t)(note_index & 0x0fu)};
    if (parameter >= 3u || note_index >= 22u) return 0u;
    return sonicell_dt1_build(out, capacity, device_id, addresses[parameter], data, sizeof data);
}

size_t sonicell_chorus_delay_feedback_build(uint8_t *out, size_t capacity, uint8_t device_id, uint8_t raw_value)
{
    static const uint8_t address[4] = {0x10u, 0x00u, 0x04u, 0x28u};
    uint8_t data[4] = {0x08u, 0x00u, (uint8_t)(raw_value >> 4), (uint8_t)(raw_value & 0x0fu)};
    if (raw_value > 196u) return 0u;
    return sonicell_dt1_build(out, capacity, device_id, address, data, sizeof data);
}

size_t sonicell_mfx_sources_build(uint8_t *out, size_t capacity, uint8_t device_id)
{
    static const uint8_t addresses[4][4] = {
        {0x10, 0x00, 0x00, 0x30}, /* MFX1 source */
        {0x10, 0x00, 0x00, 0x31}, /* MFX2 source */
        {0x10, 0x00, 0x00, 0x32}, /* MFX3 source */
        {0x10, 0x00, 0x00, 0x33}  /* Performance Chorus source */
    };
    static const uint8_t performance_source = 0x00;
    size_t used = 0;

    if (!out || capacity < SONICELL_SOURCE_MESSAGES_MAX) return 0u;
    for (size_t i = 0; i < 4u; ++i) {
        size_t n = sonicell_dt1_build(out + used, capacity - used, device_id,
                                      addresses[i], &performance_source, 1u);
        if (!n) return 0u;
        used += n;
    }
    return used;
}
