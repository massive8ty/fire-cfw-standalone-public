#include "sonicell_performance_write.h"
#include "roland_sysex.h"

#include <string.h>

static uint32_t address_value(const uint8_t address[4])
{
    return ((uint32_t)address[0] << 21) |
           ((uint32_t)address[1] << 14) |
           ((uint32_t)address[2] << 7) |
           (uint32_t)address[3];
}

static void address_from_value(uint32_t value, uint8_t address[4])
{
    address[0] = (uint8_t)((value >> 21) & 0x7fu);
    address[1] = (uint8_t)((value >> 14) & 0x7fu);
    address[2] = (uint8_t)((value >> 7) & 0x7fu);
    address[3] = (uint8_t)(value & 0x7fu);
}

bool sonicell_performance_write_block(unsigned index,
                                      sonicell_performance_write_block_t *block)
{
    if (!block || index >= SONICELL_PERFORMANCE_WRITE_BLOCK_COUNT) return false;
    memset(block, 0, sizeof *block);
    if (index == 0u) {
        block->size = 0x38u; /* Common, including the 12-character Performance name */
    } else if (index == 1u) {
        block->offset[2] = 0x02u; block->size = 0x91u; /* MFX1: 00 00 01 11 in 7-bit size digits */
    } else if (index == 2u) {
        block->offset[2] = 0x04u; block->size = 0x54u; /* Chorus */
    } else if (index == 3u) {
        block->offset[2] = 0x06u; block->size = 0x53u; /* Reverb */
    } else if (index == 4u) {
        block->offset[2] = 0x08u; block->size = 0x91u; /* MFX2 */
    } else if (index == 5u) {
        block->offset[2] = 0x0au; block->size = 0x91u; /* MFX3 */
    } else if (index <= 21u) {
        block->offset[2] = (uint8_t)(0x10u + index - 6u);
        block->size = 0x0cu; /* Performance MIDI, channels 1-16 */
    } else if (index <= 37u) {
        block->offset[2] = (uint8_t)(0x20u + index - 22u);
        block->size = 0x31u; /* Performance Part, parts 1-16 */
    } else {
        block->offset[2] = 0x60u;
        block->size = 0x58u; /* Performance Controller */
    }
    return true;
}

static bool block_source_address(unsigned index, uint8_t address[4],
                                 sonicell_performance_write_block_t *block)
{
    const uint8_t base[4] = {0x10u, 0u, 0u, 0u};
    if (!address || !sonicell_performance_write_block(index, block)) return false;
    address_from_value(address_value(base) + address_value(block->offset), address);
    return true;
}

bool sonicell_performance_write_destination(unsigned slot, unsigned index,
                                             uint8_t address[4])
{
    sonicell_performance_write_block_t block;
    uint8_t base[4];
    if (!address || slot >= 64u ||
        !sonicell_performance_write_block(index, &block)) return false;
    base[0] = 0x20u; base[1] = (uint8_t)slot; base[2] = 0u; base[3] = 0u;
    address_from_value(address_value(base) + address_value(block.offset), address);
    return true;
}

static size_t request_build(uint8_t *out, size_t capacity, uint8_t device_id,
                            const uint8_t address[4], uint16_t size)
{
    unsigned sum = 0u;
    if (!out || !address || capacity < 17u || device_id > 0x7fu || !size) return 0u;
    out[0] = 0xf0u; out[1] = 0x41u; out[2] = device_id;
    out[3] = 0u; out[4] = 0u; out[5] = 0x25u; out[6] = 0x11u;
    for (unsigned i = 0; i < 4u; ++i) {
        if (address[i] > 0x7fu) return 0u;
        out[7u + i] = address[i]; sum += address[i];
    }
    out[11] = (uint8_t)((size >> 21) & 0x7fu);
    out[12] = (uint8_t)((size >> 14) & 0x7fu);
    out[13] = (uint8_t)((size >> 7) & 0x7fu);
    out[14] = (uint8_t)(size & 0x7fu);
    sum += out[11] + out[12] + out[13] + out[14];
    out[15] = (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu);
    out[16] = 0xf7u;
    return 17u;
}

size_t sonicell_performance_write_request_build(uint8_t *out, size_t capacity,
                                                uint8_t device_id, unsigned index)
{
    sonicell_performance_write_block_t block;
    uint8_t address[4];
    if (!block_source_address(index, address, &block)) return 0u;
    return request_build(out, capacity, device_id, address, block.size);
}

static bool dt1_parse(const uint8_t *m, size_t n, uint8_t device_id,
                      uint8_t address[4], const uint8_t **data, size_t *data_length)
{
    unsigned sum = 0u;
    if (!m || !address || !data || !data_length || n < 14u ||
        m[0] != 0xf0u || m[1] != 0x41u || m[2] != device_id ||
        m[3] != 0u || m[4] != 0u || m[5] != 0x25u ||
        m[6] != 0x12u || m[n - 1u] != 0xf7u) return false;
    *data_length = n - 13u;
    if (!*data_length || *data_length > SONICELL_PERFORMANCE_WRITE_MAX_DATA) return false;
    for (unsigned i = 0; i < 4u; ++i) {
        address[i] = m[7u + i];
        if (address[i] > 0x7fu) return false;
        sum += address[i];
    }
    *data = m + 11u;
    for (size_t i = 0; i < *data_length; ++i) {
        if ((*data)[i] > 0x7fu) return false;
        sum += (*data)[i];
    }
    return m[n - 2u] == (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu);
}

size_t sonicell_performance_write_remap_dt1(
    uint8_t *out, size_t capacity, const uint8_t *incoming, size_t incoming_length,
    uint8_t device_id, unsigned slot, unsigned index)
{
    sonicell_performance_write_block_t block;
    uint8_t source[4], destination[4], incoming_address[4], mapped_address[4];
    const uint8_t *data;
    size_t data_length;
    if (!out || slot >= 64u ||
        !block_source_address(index, source, &block) ||
        !sonicell_performance_write_destination(slot, index, destination) ||
        !dt1_parse(incoming, incoming_length, device_id, incoming_address, &data, &data_length))
        return 0u;
    uint32_t source_value = address_value(source);
    uint32_t incoming_value = address_value(incoming_address);
    if (incoming_value < source_value) return 0u;
    uint32_t relative = incoming_value - source_value;
    if (relative + data_length > block.size) return 0u;
    address_from_value(address_value(destination) + relative, mapped_address);
    return sonicell_dt1_build(out, capacity, device_id, mapped_address, data, data_length);
}


#define PW_RESPONSE_TIMEOUT_MS 1000u
#define PW_MAX_RETRIES 2u

bool sonicell_performance_write_transfer_begin(
    sonicell_performance_write_transfer_t *t, uint8_t device_id, unsigned slot)
{
    if (!t || device_id > 0x7fu || slot >= 64u) return false;
    memset(t, 0, sizeof *t);
    t->device_id = device_id;
    t->slot = (uint8_t)slot;
    t->phase = SONICELL_PW_SEND_SOURCE;
    return true;
}

void sonicell_performance_write_transfer_cancel(sonicell_performance_write_transfer_t *t)
{
    if (t) t->phase = SONICELL_PW_IDLE;
}

unsigned sonicell_performance_write_transfer_completed(
    const sonicell_performance_write_transfer_t *t)
{
    if (!t) return 0u;
    return t->phase == SONICELL_PW_DONE
        ? SONICELL_PERFORMANCE_WRITE_BLOCK_COUNT
        : t->block_index;
}

size_t sonicell_performance_write_transfer_poll(
    sonicell_performance_write_transfer_t *t, uint32_t now_ms,
    uint8_t *out, size_t capacity)
{
    sonicell_performance_write_block_t block;
    uint8_t address[4];
    if (!t || !out) return 0u;
    if ((t->phase == SONICELL_PW_WAIT_SOURCE ||
         t->phase == SONICELL_PW_WAIT_VERIFY) &&
        (int32_t)(now_ms - t->deadline_ms) >= 0) {
        if (t->retries >= PW_MAX_RETRIES) {
            t->phase = SONICELL_PW_FAILED;
            return 0u;
        }
        ++t->retries;
        t->phase = t->phase == SONICELL_PW_WAIT_SOURCE
            ? SONICELL_PW_SEND_SOURCE : SONICELL_PW_SEND_VERIFY;
    }
    if ((t->phase == SONICELL_PW_SEND_SOURCE ||
         t->phase == SONICELL_PW_SEND_DESTINATION ||
         t->phase == SONICELL_PW_SEND_VERIFY) &&
        (int32_t)(now_ms - t->next_send_ms) < 0)
        return 0u;
    if (t->phase == SONICELL_PW_SEND_SOURCE)
        return sonicell_performance_write_request_build(
            out, capacity, t->device_id, t->block_index);
    if (t->phase == SONICELL_PW_SEND_VERIFY) {
        if (!sonicell_performance_write_block(t->block_index, &block) ||
            !sonicell_performance_write_destination(t->slot, t->block_index, address))
            return 0u;
        return request_build(out, capacity, t->device_id, address, block.size);
    }
    if (t->phase == SONICELL_PW_SEND_DESTINATION) {
        if (!sonicell_performance_write_destination(t->slot, t->block_index, address))
            return 0u;
        return sonicell_dt1_build(out, capacity, t->device_id, address,
                                  t->data, t->data_length);
    }
    return 0u;
}

void sonicell_performance_write_transfer_mark_sent(
    sonicell_performance_write_transfer_t *t, uint32_t now_ms)
{
    if (!t) return;
    t->next_send_ms = now_ms + 20u;
    if (t->phase == SONICELL_PW_SEND_SOURCE) {
        t->phase = SONICELL_PW_WAIT_SOURCE;
        t->deadline_ms = now_ms + PW_RESPONSE_TIMEOUT_MS;
    } else if (t->phase == SONICELL_PW_SEND_DESTINATION) {
        t->phase = SONICELL_PW_SEND_VERIFY;
        t->retries = 0u;
    } else if (t->phase == SONICELL_PW_SEND_VERIFY) {
        t->phase = SONICELL_PW_WAIT_VERIFY;
        t->deadline_ms = now_ms + PW_RESPONSE_TIMEOUT_MS;
    }
}

bool sonicell_performance_write_transfer_receive(
    sonicell_performance_write_transfer_t *t,
    const uint8_t *message, size_t length)
{
    sonicell_performance_write_block_t block;
    uint8_t expected[4], received[4];
    const uint8_t *data;
    size_t data_length;
    if (!t || !message ||
        (t->phase != SONICELL_PW_WAIT_SOURCE &&
         t->phase != SONICELL_PW_WAIT_VERIFY) ||
        !sonicell_performance_write_block(t->block_index, &block) ||
        !dt1_parse(message, length, t->device_id, received, &data, &data_length) ||
        data_length != block.size)
        return false;

    bool verify = t->phase == SONICELL_PW_WAIT_VERIFY;
    if (verify) {
        if (!sonicell_performance_write_destination(t->slot, t->block_index, expected))
            return false;
    } else {
        if (!block_source_address(t->block_index, expected, &block))
            return false;
    }
    if (memcmp(received, expected, sizeof expected) != 0) return false;

    if (!verify) {
        memcpy(t->data, data, data_length);
        t->data_length = (uint16_t)data_length;
        t->phase = SONICELL_PW_SEND_DESTINATION;
        t->retries = 0u;
        return true;
    }
    if (memcmp(t->data, data, data_length) != 0) {
        t->phase = SONICELL_PW_FAILED;
        return false;
    }
    ++t->block_index;
    t->retries = 0u;
    t->data_length = 0u;
    t->phase = t->block_index >= SONICELL_PERFORMANCE_WRITE_BLOCK_COUNT
        ? SONICELL_PW_DONE : SONICELL_PW_SEND_SOURCE;
    return true;
}
