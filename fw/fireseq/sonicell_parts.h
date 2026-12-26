#ifndef SONICELL_PARTS_H
#define SONICELL_PARTS_H

#include <stdbool.h>
#include <stdint.h>

#define SONICELL_PART_COUNT 16u

typedef enum {
    SONICELL_ROUTE_LR = 0,
    SONICELL_ROUTE_MFX1 = 1,
    SONICELL_ROUTE_MFX2 = 2,
    SONICELL_ROUTE_MFX3 = 3,
    SONICELL_ROUTE_COUNT = 4
} sonicell_route_t;

/* Returns false for invalid Part/route; leaves the allocation unchanged. */
bool sonicell_part_route_set(uint8_t routes[SONICELL_PART_COUNT], unsigned part,
                             sonicell_route_t route);
sonicell_route_t sonicell_part_route_get(const uint8_t routes[SONICELL_PART_COUNT],
                                         unsigned part);
/* Replace invalid stored values with L/R; returns number of repaired entries. */
unsigned sonicell_parts_sanitize(uint8_t routes[SONICELL_PART_COUNT]);

#endif
