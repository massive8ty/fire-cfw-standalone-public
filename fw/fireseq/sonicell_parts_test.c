#include "sonicell_parts.h"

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
    puts("SonicCell Part routing model tests: OK");
    return 0;
}
