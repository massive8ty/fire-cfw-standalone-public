#include "sonicell_user_performance.h"

#include <string.h>

bool sonicell_user_performance_slot_position(unsigned slot, unsigned *page, unsigned *row)
{
    if (slot >= SONICELL_USER_PERFORMANCE_COUNT || !page || !row) return false;
    *page = slot / SONICELL_USER_PERFORMANCE_PAGE_SIZE;
    *row = slot % SONICELL_USER_PERFORMANCE_PAGE_SIZE;
    return true;
}

bool sonicell_user_performance_cursor_move(unsigned *page, unsigned *row, int direction)
{
    if (!page || !row || *page >= SONICELL_USER_PERFORMANCE_PAGE_COUNT ||
        *row >= SONICELL_USER_PERFORMANCE_PAGE_SIZE || !direction) return false;
    unsigned slot = *page * SONICELL_USER_PERFORMANCE_PAGE_SIZE + *row;
    if (direction > 0) {
        if (slot + 1u >= SONICELL_USER_PERFORMANCE_COUNT) return false;
        ++slot;
    } else {
        if (slot == 0u) return false;
        --slot;
    }
    *page = slot / SONICELL_USER_PERFORMANCE_PAGE_SIZE;
    *row = slot % SONICELL_USER_PERFORMANCE_PAGE_SIZE;
    return true;
}

bool sonicell_user_performance_select_build(uint8_t *out, size_t capacity,
                                             unsigned midi_channel, unsigned slot)
{
    if (!out || capacity < SONICELL_USER_PERFORMANCE_SELECT_MAX ||
        midi_channel < 1u || midi_channel > 16u || slot >= SONICELL_USER_PERFORMANCE_COUNT) return false;
    uint8_t status = (uint8_t)(0xb0u | (midi_channel - 1u));
    out[0] = status; out[1] = 0u; out[2] = SONICELL_USER_PERFORMANCE_MSB;
    out[3] = status; out[4] = 32u; out[5] = 0u;
    out[6] = (uint8_t)(0xc0u | (midi_channel - 1u)); out[7] = (uint8_t)slot;
    return true;
}

bool sonicell_user_performance_address(unsigned slot, uint8_t address[4])
{
    if (!address || slot >= SONICELL_USER_PERFORMANCE_COUNT) return false;
    address[0] = 0x20u;
    address[1] = (uint8_t)slot;
    address[2] = 0u;
    address[3] = 0u;
    return true;
}

size_t sonicell_user_performance_request_build(uint8_t *out, size_t capacity,
                                                uint8_t device_id, unsigned slot)
{
    uint8_t address[4];
    const uint8_t size[4] = {0u, 0u, 0u, SONICELL_USER_PERFORMANCE_NAME_LENGTH};
    unsigned sum = 0u;
    if (!out || capacity < SONICELL_USER_PERFORMANCE_REQUEST_MAX ||
        device_id > 0x7fu || !sonicell_user_performance_address(slot, address)) return 0u;
    out[0] = 0xf0u; out[1] = 0x41u; out[2] = device_id;
    out[3] = 0u; out[4] = 0u; out[5] = 0x25u; out[6] = 0x11u;
    for (unsigned i = 0; i < 4u; ++i) { out[7u + i] = address[i]; sum += address[i]; }
    for (unsigned i = 0; i < 4u; ++i) { out[11u + i] = size[i]; sum += size[i]; }
    out[15] = (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu);
    out[16] = 0xf7u;
    return SONICELL_USER_PERFORMANCE_REQUEST_MAX;
}

bool sonicell_user_performance_response_parse(
    const uint8_t *message, size_t length, unsigned *slot,
    char name[SONICELL_USER_PERFORMANCE_NAME_LENGTH + 1u])
{
    unsigned sum = 0u;
    if (!message || !slot || !name ||
        length != SONICELL_USER_PERFORMANCE_RESPONSE_MAX ||
        message[0] != 0xf0u || message[1] != 0x41u ||
        message[2] != SONICELL_USER_PERFORMANCE_DEVICE_ID ||
        message[3] != 0u || message[4] != 0u || message[5] != 0x25u ||
        message[6] != 0x12u || message[7] != 0x20u ||
        message[8] >= SONICELL_USER_PERFORMANCE_COUNT ||
        message[9] != 0u || message[10] != 0u || message[24] != 0xf7u)
        return false;

    for (unsigned i = 0; i < 4u; ++i) sum += message[7u + i];
    for (unsigned i = 0; i < SONICELL_USER_PERFORMANCE_NAME_LENGTH; ++i) {
        uint8_t c = message[11u + i];
        if (c < 32u || c > 127u) return false;
        name[i] = (char)c;
        sum += c;
    }
    if (message[23] != (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu)) return false;
    name[SONICELL_USER_PERFORMANCE_NAME_LENGTH] = '\0';
    for (int i = (int)SONICELL_USER_PERFORMANCE_NAME_LENGTH - 1;
         i >= 0 && name[i] == ' '; --i) name[i] = '\0';
    *slot = message[8];
    return true;
}
