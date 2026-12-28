#include "projects_name_sysex.h"
#include "roland_sysex.h"

#include <string.h>

size_t projects_name_sysex_build(uint8_t *out, size_t capacity,
                                 uint8_t device_id, const char *name)
{
    static const uint8_t temporary_performance_common_name[4] = {
        0x10u, 0x00u, 0x00u, 0x00u
    };
    uint8_t data[12];
    if (!out || !name || device_id > 0x7fu ||
        capacity < PROJECTS_NAME_SYSEX_MESSAGE_MAX ||
        strlen(name) != sizeof data) return 0u;
    for (unsigned i = 0; i < sizeof data; ++i) {
        unsigned char c = (unsigned char)name[i];
        if (c < 32u || c > 126u) return 0u;
        data[i] = (uint8_t)c;
    }
    return sonicell_dt1_build(out, capacity, device_id,
                              temporary_performance_common_name,
                              data, sizeof data);
}
