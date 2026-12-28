#ifndef SONICELL_PERFORMANCE_WRITE_H
#define SONICELL_PERFORMANCE_WRITE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Roland SonicCell Performance memory map (Owner's Manual, MIDI Implementation).
 * RQ1 sizes are four 7-bit digits. In particular, MFX total size 00 00 01 11
 * is 145 bytes, not 0x111 (273) bytes.
 */
#define SONICELL_PERFORMANCE_WRITE_BLOCK_COUNT 39u
#define SONICELL_PERFORMANCE_WRITE_MAX_DATA 256u
#define SONICELL_PERFORMANCE_WRITE_MAX_SYSEX (SONICELL_PERFORMANCE_WRITE_MAX_DATA + 13u)
#define SONICELL_PERFORMANCE_WRITE_TOTAL_BYTES 1722u
#define SONICELL_PERFORMANCE_WRITE_DEVICE_ID 0x10u

typedef struct {
    uint8_t offset[4]; /* offset from 10 00 00 00 / 20 <slot> 00 00 */
    uint16_t size;
} sonicell_performance_write_block_t;

bool sonicell_performance_write_block(unsigned index,
                                      sonicell_performance_write_block_t *block);
size_t sonicell_performance_write_request_build(uint8_t *out, size_t capacity,
                                                uint8_t device_id, unsigned index);
bool sonicell_performance_write_destination(unsigned slot, unsigned index,
                                             uint8_t address[4]);
/* Validates a source DT1 packet, remaps its address to a User Performance slot,
 * and rebuilds the checksum. Hardware acceptance of User-area DT1 writes remains
 * a device test requirement; callers must use an explicit overwrite confirmation.
 */
size_t sonicell_performance_write_remap_dt1(
    uint8_t *out, size_t capacity, const uint8_t *incoming, size_t incoming_length,
    uint8_t device_id, unsigned slot, unsigned index);

#endif
