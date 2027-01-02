#include "sonicell_patch_name.h"
#include "roland_sysex.h"

#include <string.h>

bool sonicell_patch_name_address(unsigned part, bool rhythm, uint8_t address[4])
{
    if (!address || part >= 16u) return false;
    address[0] = (uint8_t)(0x11u + part / 4u);
    address[1] = (uint8_t)((part % 4u) * 0x20u + (rhythm ? 0x10u : 0u));
    address[2] = 0u;
    address[3] = 0u;
    return true;
}

size_t sonicell_patch_name_request_build(uint8_t *out, size_t capacity,
                                         uint8_t device_id, unsigned part, bool rhythm)
{
    uint8_t address[4];
    const uint8_t size[4] = {0u, 0u, 0u, SONICELL_PATCH_NAME_LENGTH};
    if (!sonicell_patch_name_address(part, rhythm, address)) return 0u;
    return sonicell_rq1_build(out, capacity, device_id, address, size);
}

bool sonicell_patch_name_response_parse(const uint8_t *message, size_t length,
                                        unsigned *part, bool rhythm,
                                        char name[SONICELL_PATCH_NAME_LENGTH + 1u])
{
    unsigned sum = 0u, decoded_part;
    uint8_t expected_offset = rhythm ? 0x10u : 0u;
    if (!message || !part || !name || length != SONICELL_PATCH_NAME_RESPONSE_MAX ||
        message[0] != 0xf0u || message[1] != 0x41u ||
        message[3] != 0u || message[4] != 0u || message[5] != 0x25u ||
        message[6] != 0x12u || message[24] != 0xf7u) return false;
    if (message[7] < 0x11u || message[7] > 0x14u ||
        message[8] > 0x70u || (message[8] % 0x20u) != expected_offset ||
        message[9] != 0u || message[10] != 0u) return false;
    decoded_part = ((unsigned)message[7] - 0x11u) * 4u + message[8] / 0x20u;
    if (decoded_part >= 16u) return false;
    for (unsigned i = 0; i < 4u; ++i) sum += message[7u + i];
    for (unsigned i = 0; i < SONICELL_PATCH_NAME_LENGTH; ++i) {
        uint8_t c = message[11u + i];
        if (c < 32u || c > 127u) return false;
        name[i] = (char)c;
        sum += c;
    }
    if (message[23] != (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu)) return false;
    name[SONICELL_PATCH_NAME_LENGTH] = 0;
    for (int i = (int)SONICELL_PATCH_NAME_LENGTH - 1; i >= 0 && name[i] == ' '; --i)
        name[i] = 0;
    *part = decoded_part;
    return true;
}


bool sonicell_rhythm_tone_name_address(unsigned part, unsigned key, uint8_t address[4])
{
    if (!address || part >= 16u || key < 21u || key > 108u) return false;
    /* The Rhythm Tone name table is indexed from MIDI key 13; each key
       advances two base-128 address units. The editable key range starts at 21. */
    unsigned offset = (key - 13u) * 2u;
    address[0] = (uint8_t)(0x11u + part / 4u);
    address[1] = (uint8_t)((part % 4u) * 0x20u + 0x10u + (offset >> 7));
    address[2] = (uint8_t)(offset & 0x7fu);
    address[3] = 0u;
    return true;
}

size_t sonicell_rhythm_tone_name_request_build(uint8_t *out, size_t capacity,
                                               uint8_t device_id, unsigned part, unsigned key)
{
    uint8_t address[4];
    const uint8_t size[4] = {0u, 0u, 0u, SONICELL_PATCH_NAME_LENGTH};
    if (!sonicell_rhythm_tone_name_address(part, key, address)) return 0u;
    return sonicell_rq1_build(out, capacity, device_id, address, size);
}

bool sonicell_rhythm_tone_name_response_parse(const uint8_t *message, size_t length,
                                              unsigned part, unsigned key,
                                              char name[SONICELL_PATCH_NAME_LENGTH + 1u])
{
    uint8_t address[4];
    unsigned sum = 0u;
    if (!message || !name || !sonicell_rhythm_tone_name_address(part, key, address) ||
        length != SONICELL_PATCH_NAME_RESPONSE_MAX ||
        message[0] != 0xf0u || message[1] != 0x41u ||
        message[3] != 0u || message[4] != 0u || message[5] != 0x25u ||
        message[6] != 0x12u || message[24] != 0xf7u ||
        message[7] != address[0] || message[8] != address[1] ||
        message[9] != address[2] || message[10] != address[3]) return false;
    for (unsigned i = 0; i < 4u; ++i) sum += message[7u + i];
    for (unsigned i = 0; i < SONICELL_PATCH_NAME_LENGTH; ++i) {
        uint8_t ch = message[11u + i];
        if (ch < 32u || ch > 127u) return false;
        name[i] = (char)ch;
        sum += ch;
    }
    if (message[23] != (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu)) return false;
    name[SONICELL_PATCH_NAME_LENGTH] = 0;
    for (int i = (int)SONICELL_PATCH_NAME_LENGTH - 1; i >= 0 && name[i] == ' '; --i)
        name[i] = 0;
    return true;
}
