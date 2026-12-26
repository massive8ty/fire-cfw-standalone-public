#include "sonicell_parts.h"
#include "roland_sysex.h"

size_t sonicell_part_route_build(uint8_t *out, size_t capacity, uint8_t device_id,
                                 unsigned part, sonicell_route_t route)
{
    uint8_t assign_address[4], select_address[4], value;
    size_t used = 0, n;

    if (!out || part >= SONICELL_PART_COUNT || route >= SONICELL_ROUTE_COUNT ||
        capacity < SONICELL_PART_ROUTE_MAX) return 0u;

    assign_address[0] = 0x10u;
    assign_address[1] = 0x00u;
    assign_address[2] = (uint8_t)(0x20u + part);
    assign_address[3] = 0x1fu;

    /* SonicCell Part Output Assign: 0=MFX, 1=A (main L/R), 13=PATCH. */
    value = route == SONICELL_ROUTE_LR ? 0x01u : 0x00u;
    n = sonicell_dt1_build(out, capacity, device_id, assign_address, &value, 1u);
    if (!n) return 0u;
    used += n;

    if (route != SONICELL_ROUTE_LR) {
        select_address[0] = 0x10u;
        select_address[1] = 0x00u;
        select_address[2] = (uint8_t)(0x20u + part);
        select_address[3] = 0x20u;
        value = (uint8_t)(route - SONICELL_ROUTE_MFX1);
        n = sonicell_dt1_build(out + used, capacity - used, device_id,
                               select_address, &value, 1u);
        if (!n) return 0u;
        used += n;
    }
    return used;
}

size_t sonicell_part_routes_build(uint8_t *out, size_t capacity, uint8_t device_id,
                                  const uint8_t routes[SONICELL_PART_COUNT])
{
    size_t used = 0;
    if (!out || !routes || capacity < SONICELL_PART_ROUTES_MAX) return 0u;
    for (unsigned part = 0; part < SONICELL_PART_COUNT; ++part) {
        sonicell_route_t route = sonicell_part_route_get(routes, part);
        size_t n = sonicell_part_route_build(out + used, capacity - used,
                                            device_id, part, route);
        if (!n) return 0u;
        used += n;
    }
    return used;
}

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
