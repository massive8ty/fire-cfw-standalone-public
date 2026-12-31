#include "sonicell_patch_name.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void checksum(uint8_t *message)
{
    unsigned sum = 0u;
    for (unsigned i = 7u; i < 23u; ++i) sum += message[i];
    message[23] = (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu);
}

int main(void)
{
    uint8_t address[4], request[SONICELL_PATCH_NAME_REQUEST_MAX];
    assert(sonicell_patch_name_address(0u, false, address));
    assert(address[0] == 0x11u && address[1] == 0u);
    assert(sonicell_patch_name_address(0u, true, address));
    assert(address[0] == 0x11u && address[1] == 0x10u);
    assert(sonicell_patch_name_address(5u, true, address));
    assert(address[0] == 0x12u && address[1] == 0x30u);
    assert(sonicell_patch_name_address(15u, false, address));
    assert(address[0] == 0x14u && address[1] == 0x60u);
    assert(sonicell_patch_name_address(15u, true, address));
    assert(address[0] == 0x14u && address[1] == 0x70u);
    assert(!sonicell_patch_name_address(16u, false, address));
    assert(sonicell_patch_name_request_build(request, sizeof request, 0x10u, 4u, false) == sizeof request);
    assert(request[7] == 0x12u && request[8] == 0u);
    assert(request[14] == 12u && request[16] == 0xf7u);
    assert(sonicell_patch_name_request_build(request, sizeof request, 0x10u, 4u, true) == sizeof request);
    assert(request[7] == 0x12u && request[8] == 0x10u);

    uint8_t response[SONICELL_PATCH_NAME_RESPONSE_MAX] = {
        0xf0u,0x41u,0x10u,0u,0u,0x25u,0x12u,
        0x12u,0x20u,0u,0u,
        'R','i','c','h',' ','G','r','a','n','d',' ',' ',
        0u,0xf7u
    };
    checksum(response);
    unsigned part = 99u;
    char name[SONICELL_PATCH_NAME_LENGTH + 1u];
    assert(sonicell_patch_name_response_parse(response, sizeof response, &part, false, name));
    assert(part == 5u);
    assert(strcmp(name, "Rich Grand") == 0);
    assert(!sonicell_patch_name_response_parse(response, sizeof response, &part, true, name));

    response[8] = 0x30u; /* Rhythm Common for Part 6. */
    checksum(response);
    assert(sonicell_patch_name_response_parse(response, sizeof response, &part, true, name));
    assert(part == 5u && strcmp(name, "Rich Grand") == 0);
    assert(!sonicell_patch_name_response_parse(response, sizeof response, &part, false, name));

    response[23] ^= 1u;
    assert(!sonicell_patch_name_response_parse(response, sizeof response, &part, true, name));
    puts("SonicCell patch/rhythm-name SysEx tests passed");
    return 0;
}
