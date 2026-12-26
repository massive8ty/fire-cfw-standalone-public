#include "sonicell_parts.h"\n#include <stdlib.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    uint8_t routes[SONICELL_PART_COUNT] = {0};
    assert(sonicell_part_route_get(routes, 0) == SONICELL_ROUTE_LR);
    assert(sonicell_part_route_set(routes, 0, SONICELL_ROUTE_MFX1));
    assert(sonicell_part_route_set(routes, 1, SONICELL_ROUTE_MFX2));
    assert(sonicell_part_route_set(routes, 2, SONICELL_ROUTE_MFX3));
    assert(sonicell_part_route_set(routes, 15, SONICELL_ROUTE_LR));
    assert(sonicell_part_route_get(routes, 0) == SONICELL_ROUTE_MFX1);
    assert(sonicell_part_route_get(routes, 1) == SONICELL_ROUTE_MFX2);
    assert(sonicell_part_route_get(routes, 2) == SONICELL_ROUTE_MFX3);
    assert(sonicell_part_route_get(routes, 15) == SONICELL_ROUTE_LR);

    uint8_t before[SONICELL_PART_COUNT];
    memcpy(before, routes, sizeof before);
    assert(!sonicell_part_route_set(routes, 16, SONICELL_ROUTE_MFX1));
    assert(!sonicell_part_route_set(routes, 0, (sonicell_route_t)4));
    assert(memcmp(before, routes, sizeof routes) == 0);

    routes[3] = 0x7f;
    routes[8] = 0xff;
    assert(sonicell_part_route_get(routes, 3) == SONICELL_ROUTE_LR);
    assert(sonicell_parts_sanitize(routes) == 2u);
    assert(routes[3] == SONICELL_ROUTE_LR && routes[8] == SONICELL_ROUTE_LR);
    assert(sonicell_parts_sanitize(routes) == 0u);
    {
        uint8_t msg[SONICELL_PART_ROUTE_MAX];
        size_t n = sonicell_part_route_build(msg, sizeof msg, 0x10, 0, SONICELL_ROUTE_LR);
        assert(n == 14u);
        assert(msg[7] == 0x10 && msg[8] == 0x00 && msg[9] == 0x20 && msg[10] == 0x1f);
        assert(msg[11] == 0x01 && msg[13] == 0xf7);
        n = sonicell_part_route_build(msg, sizeof msg, 0x10, 15, SONICELL_ROUTE_MFX3);
        assert(n == 28u);
        assert(msg[7] == 0x10 && msg[8] == 0x00 && msg[9] == 0x2f && msg[10] == 0x1f);
        assert(msg[11] == 0x00 && msg[13] == 0xf7);
        assert(msg[21] == 0x10 && msg[22] == 0x00 && msg[23] == 0x2f && msg[24] == 0x20);
        assert(msg[25] == 0x02 && msg[27] == 0xf7);
        assert(sonicell_part_route_build(msg, 13, 0x10, 0, SONICELL_ROUTE_LR) == 0u);
        assert(sonicell_part_route_build(msg, sizeof msg, 0x10, 16, SONICELL_ROUTE_LR) == 0u);
        uint8_t all[SONICELL_PART_ROUTES_MAX];
        assert(sonicell_part_routes_build(all, sizeof all, 0x10, routes) > 0u);
        assert(sonicell_part_routes_build(all, sizeof all - 1u, 0x10, routes) == 0u);
    }
    puts("SonicCell Part routing model + DT1 output tests: OK");
    return 0;
}
