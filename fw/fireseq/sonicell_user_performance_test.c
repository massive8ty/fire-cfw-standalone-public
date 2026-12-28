#include "sonicell_user_performance.h"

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
    unsigned page = 0u, row = 0u;
    assert(sonicell_user_performance_slot_position(0u, &page, &row) && page == 0u && row == 0u);
    assert(sonicell_user_performance_slot_position(7u, &page, &row) && page == 0u && row == 7u);
    assert(sonicell_user_performance_slot_position(8u, &page, &row) && page == 1u && row == 0u);
    assert(sonicell_user_performance_slot_position(31u, &page, &row) && page == 3u && row == 7u);
    assert(!sonicell_user_performance_slot_position(32u, &page, &row));
    page = 0u; row = 7u;
    assert(sonicell_user_performance_cursor_move(&page, &row, 1) && page == 1u && row == 0u);
    assert(sonicell_user_performance_cursor_move(&page, &row, -1) && page == 0u && row == 7u);
    page = 3u; row = 7u;
    assert(!sonicell_user_performance_cursor_move(&page, &row, 1));
    page = 0u; row = 0u;
    assert(!sonicell_user_performance_cursor_move(&page, &row, -1));

    uint8_t address[4], request[SONICELL_USER_PERFORMANCE_REQUEST_MAX];
    uint8_t select[SONICELL_USER_PERFORMANCE_SELECT_MAX];
    assert(sonicell_user_performance_select_build(select, sizeof select, 1u, 0u));
    assert(select[0] == 0xb0u && select[1] == 0u && select[2] == 85u);
    assert(select[3] == 0xb0u && select[4] == 32u && select[5] == 0u);
    assert(select[6] == 0xc0u && select[7] == 0u);
    assert(sonicell_user_performance_select_build(select, sizeof select, 16u, 31u));
    assert(select[0] == 0xbfu && select[6] == 0xcfu && select[7] == 31u);
    assert(!sonicell_user_performance_select_build(select, sizeof select, 0u, 0u));
    assert(!sonicell_user_performance_select_build(select, sizeof select, 17u, 0u));
    assert(!sonicell_user_performance_select_build(select, sizeof select, 1u, 32u));
    assert(sonicell_user_performance_address(0u, address));
    assert(address[0] == 0x20u && address[1] == 0u);
    assert(sonicell_user_performance_address(31u, address));
    assert(address[0] == 0x20u && address[1] == 31u);
    assert(!sonicell_user_performance_address(32u, address));
    assert(sonicell_user_performance_request_build(request, sizeof request, 0x10u, 31u) == sizeof request);
    assert(request[7] == 0x20u && request[8] == 31u);
    assert(request[14] == 12u && request[16] == 0xf7u);
    assert(sonicell_user_performance_request_build(request, sizeof request, 0x80u, 0u) == 0u);

    uint8_t response[SONICELL_USER_PERFORMANCE_RESPONSE_MAX] = {
        0xf0u,0x41u,0x10u,0u,0u,0x25u,0x12u,
        0x20u,31u,0u,0u,
        'M','I','N','I','M','A','L',' ',' ',' ',' ',' ',
        0u,0xf7u
    };
    checksum(response);
    unsigned slot = 99u;
    char name[SONICELL_USER_PERFORMANCE_NAME_LENGTH + 1u];
    assert(sonicell_user_performance_response_parse(response, sizeof response, &slot, name));
    assert(slot == 31u && strcmp(name, "MINIMAL") == 0);
    response[23] ^= 1u;
    assert(!sonicell_user_performance_response_parse(response, sizeof response, &slot, name));
    response[23] ^= 1u;
    response[2] = 0x11u;
    assert(!sonicell_user_performance_response_parse(response, sizeof response, &slot, name));
    response[2] = SONICELL_USER_PERFORMANCE_DEVICE_ID;
    response[8] = 32u;
    checksum(response);
    assert(!sonicell_user_performance_response_parse(response, sizeof response, &slot, name));
    puts("SonicCell User Performance name tests passed");
    return 0;
}
