#ifndef SONICELL_PATCH_NAME_H
#define SONICELL_PATCH_NAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SONICELL_PATCH_NAME_LENGTH 12u
#define SONICELL_PATCH_NAME_REQUEST_MAX 17u
#define SONICELL_PATCH_NAME_RESPONSE_MAX 25u

/* Performance parts occupy 0x11 00/20/40/60 00 00 through 0x14 60 00 00.
   Patch Common starts at each part's base; its first 12 bytes are the ASCII name. */
bool sonicell_patch_name_address(unsigned part, uint8_t address[4]);
size_t sonicell_patch_name_request_build(uint8_t *out, size_t capacity,
                                         uint8_t device_id, unsigned part);
bool sonicell_patch_name_response_parse(const uint8_t *message, size_t length,
                                        unsigned *part, char name[SONICELL_PATCH_NAME_LENGTH + 1u]);

#endif
