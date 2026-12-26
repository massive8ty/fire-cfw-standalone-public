#include "roland_sysex.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const uint8_t address[4] = {0x10, 0x00, 0x04, 0x00};
    static const uint8_t delay_type[1] = {0x02};
    static const uint8_t expected[14] = {
        0xf0, 0x41, 0x10, 0x00, 0x00, 0x25, 0x12,
        0x10, 0x00, 0x04, 0x00, 0x02, 0x6a, 0xf7
    };
    uint8_t out[32];
    size_t n;

    n = sonicell_dt1_build(out, sizeof out, 0x10, address,
                           delay_type, sizeof delay_type);
    assert(n == sizeof expected);
    assert(memcmp(out, expected, sizeof expected) == 0);

    /* Zero-length data is valid and still includes address, checksum and F7. */
    n = sonicell_dt1_build(out, sizeof out, 0x10, address, NULL, 0);
    assert(n == 13u);
    assert(out[0] == 0xf0 && out[11] == 0x6c && out[12] == 0xf7);

    assert(sonicell_dt1_build(out, 13, 0x10, address,
                              delay_type, sizeof delay_type) == 0u);
    assert(sonicell_dt1_build(out, sizeof out, 0x80, address,
                              delay_type, sizeof delay_type) == 0u);

    {
        uint8_t bad_address[4] = {0x10, 0x80, 0x04, 0x00};
        assert(sonicell_dt1_build(out, sizeof out, 0x10, bad_address,
                                  delay_type, sizeof delay_type) == 0u);
    }
    {
        uint8_t bad_data[1] = {0x80};
        assert(sonicell_dt1_build(out, sizeof out, 0x10, address,
                                  bad_data, sizeof bad_data) == 0u);
    }
    assert(sonicell_dt1_build(NULL, sizeof out, 0x10, address,
                              delay_type, sizeof delay_type) == 0u);

    puts("SonicCell Roland DT1 tests: OK");
    return 0;
}
