#include "sonicell_parts.h"

bool sonicell_part_route_set(uint8_t routes[SONICELL_PART_COUNT], unsigned part,
                             sonicell_route_t route)
{
    if (!routes || part >= SONICELL_PART_COUNT ||
        route < SONICELL_ROUTE_LR || route >= SONICELL_ROUTE_COUNT) return false;
    routes[part] = (uint8_t)route;
    return true;
}

sonicell_route_t sonicell_part_route_get(const uint8_t routes[SONICELL_PART_COUNT],
                                         unsigned part)
{
    if (!routes || part >= SONICELL_PART_COUNT || routes[part] >= SONICELL_ROUTE_COUNT)
        return SONICELL_ROUTE_LR;
    return (sonicell_route_t)routes[part];
}

unsigned sonicell_parts_sanitize(uint8_t routes[SONICELL_PART_COUNT])
{
    unsigned repaired = 0;
    if (!routes) return 0;
    for (unsigned i = 0; i < SONICELL_PART_COUNT; ++i) {
        if (routes[i] >= SONICELL_ROUTE_COUNT) {
            routes[i] = SONICELL_ROUTE_LR;
            ++repaired;
        }
    }
    return repaired;
}
