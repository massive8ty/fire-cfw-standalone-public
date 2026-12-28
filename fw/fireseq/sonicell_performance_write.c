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
