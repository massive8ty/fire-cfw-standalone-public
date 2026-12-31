#ifndef SONICELL_PATCH_NAME_H
#define SONICELL_PATCH_NAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SONICELL_PATCH_NAME_LENGTH 12u
#define SONICELL_PATCH_NAME_REQUEST_MAX 17u
#define SONICELL_PATCH_NAME_RESPONSE_MAX 25u

/* Performance part Patch Common is at 0x11..0x14, offset 00 00 00.
   Rhythm Common is at the same part base plus offset 10 00 00.
   Both name fields contain twelve ASCII characters. */
bool sonicell_patch_name_address(unsigned part, bool rhythm, uint8_t address[4]);
size_t sonicell_patch_name_request_build(uint8_t *out, size_t capacity,
                                         uint8_t device_id, unsigned part, bool rhythm);
bool sonicell_patch_name_response_parse(const uint8_t *message, size_t length,
                                        unsigned *part, bool rhythm,
                                        char name[SONICELL_PATCH_NAME_LENGTH + 1u]);

#endif
