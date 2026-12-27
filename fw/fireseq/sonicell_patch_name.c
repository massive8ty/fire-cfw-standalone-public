#include "sonicell_patch_name.h"

#include <string.h>

bool sonicell_patch_name_address(unsigned part, uint8_t address[4])
{
    if (!address || part >= 16u) return false;
    address[0] = (uint8_t)(0x11u + part / 4u);
    address[1] = (uint8_t)((part % 4u) * 0x20u);
    address[2] = 0u;
    address[3] = 0u;
    return true;
}

size_t sonicell_patch_name_request_build(uint8_t *out, size_t capacity,
                                         uint8_t device_id, unsigned part)
{
    uint8_t address[4];
    const uint8_t size[4] = {0u, 0u, 0u, SONICELL_PATCH_NAME_LENGTH};
    unsigned sum = 0u;
    if (!out || capacity < SONICELL_PATCH_NAME_REQUEST_MAX ||
        device_id > 0x7fu || !sonicell_patch_name_address(part, address)) return 0u;
    out[0] = 0xf0u; out[1] = 0x41u; out[2] = device_id;
    out[3] = 0u; out[4] = 0u; out[5] = 0x25u; out[6] = 0x11u;
    for (unsigned i = 0; i < 4u; ++i) { out[7u + i] = address[i]; sum += address[i]; }
    for (unsigned i = 0; i < 4u; ++i) { out[11u + i] = size[i]; sum += size[i]; }
    out[15] = (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu);
    out[16] = 0xf7u;
    return SONICELL_PATCH_NAME_REQUEST_MAX;
}

bool sonicell_patch_name_response_parse(const uint8_t *message, size_t length,
                                        unsigned *part, char name[SONICELL_PATCH_NAME_LENGTH + 1u])
{
    unsigned sum = 0u, decoded_part;
    if (!message || !part || !name || length != SONICELL_PATCH_NAME_RESPONSE_MAX ||
        message[0] != 0xf0u || message[1] != 0x41u ||
        message[3] != 0u || message[4] != 0u || message[5] != 0x25u ||
        message[6] != 0x12u || message[24] != 0xf7u) return false;
    if (message[7] < 0x11u || message[7] > 0x14u ||
        message[8] > 0x60u || (message[8] % 0x20u) != 0u ||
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
