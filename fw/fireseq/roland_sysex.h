#ifndef ROLAND_SYSEX_H
#define ROLAND_SYSEX_H

#include <stddef.h>
#include <stdint.h>

/* Build a Roland SonicCell DT1 message.
 * Returns the complete message length, or 0 for invalid input / insufficient capacity.
 * Address and payload bytes must be 7-bit values. The caller owns the output buffer.
 */
size_t sonicell_dt1_build(uint8_t *out, size_t capacity, uint8_t device_id,
                          const uint8_t address[4], const uint8_t *data,
                          size_t data_length);

/* Build a Roland SonicCell RQ1 request (17-byte message). */
size_t sonicell_rq1_build(uint8_t *out, size_t capacity, uint8_t device_id,
                          const uint8_t address[4], const uint8_t size[4]);

#endif
