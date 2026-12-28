#ifndef SONICELL_USER_PERFORMANCE_H
#define SONICELL_USER_PERFORMANCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SONICELL_USER_PERFORMANCE_COUNT 32u
#define SONICELL_USER_PERFORMANCE_DEVICE_ID 0x10u
#define SONICELL_USER_PERFORMANCE_NAME_LENGTH 12u
#define SONICELL_USER_PERFORMANCE_REQUEST_MAX 17u
#define SONICELL_USER_PERFORMANCE_RESPONSE_MAX 25u
#define SONICELL_USER_PERFORMANCE_SELECT_MAX 8u
#define SONICELL_USER_PERFORMANCE_MSB 85u

/* Build Bank Select MSB/LSB + Program Change for a 1-based MIDI channel and zero-based slot. */
bool sonicell_user_performance_select_build(uint8_t *out, size_t capacity,
                                             unsigned midi_channel, unsigned slot);

/* User Performance Common name: 0x20, slot index, 0x00, 0x00; 12 ASCII bytes. */
bool sonicell_user_performance_address(unsigned slot, uint8_t address[4]);
size_t sonicell_user_performance_request_build(uint8_t *out, size_t capacity,
                                                uint8_t device_id, unsigned slot);
bool sonicell_user_performance_response_parse(
    const uint8_t *message, size_t length, unsigned *slot,
    char name[SONICELL_USER_PERFORMANCE_NAME_LENGTH + 1u]);

#endif
