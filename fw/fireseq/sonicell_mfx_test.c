#include "sonicell_mfx.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const uint8_t expected_addresses[4][4] = {
        {0x10, 0x00, 0x00, 0x30},
        {0x10, 0x00, 0x00, 0x31},
        {0x10, 0x00, 0x00, 0x32},
        {0x10, 0x00, 0x00, 0x33}
    };
    uint8_t out[SONICELL_SOURCE_MESSAGES_MAX];
    size_t n = sonicell_mfx_sources_build(out, sizeof out, 0x10);
    assert(n == sizeof out);

    for (size_t i = 0; i < 4u; ++i) {
        const uint8_t *m = out + i * 14u;
        assert(m[0] == 0xf0 && m[1] == 0x41 && m[2] == 0x10);
        assert(m[5] == 0x25 && m[6] == 0x12);
        assert(memcmp(m + 7, expected_addresses[i], 4u) == 0);
        assert(m[11] == 0x00); /* PFM */
        assert(m[12] == (uint8_t)((128u - ((0x10u + expected_addresses[i][3]) & 0x7fu)) & 0x7fu));
        assert(m[13] == 0xf7);
    }
    assert(sonicell_mfx_sources_build(out, sizeof out - 1u, 0x10) == 0u);
    assert(sonicell_mfx_sources_build(out, sizeof out, 0x80) == 0u);
    puts("SonicCell Performance source tests: OK");
    return 0;
}
