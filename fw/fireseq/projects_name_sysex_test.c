#include "projects_name_sysex.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    uint8_t message[PROJECTS_NAME_SYSEX_MESSAGE_MAX];
    const char name[] = "261228-DRIFT";
    unsigned sum = 0u;

    assert(strlen(name) == 12u);
    assert(projects_name_sysex_build(message, sizeof message, 0x10u, name) == sizeof message);
    assert(message[0] == 0xf0u && message[1] == 0x41u && message[2] == 0x10u);
    assert(message[5] == 0x25u && message[6] == 0x12u);
    assert(message[7] == 0x10u && message[8] == 0u && message[9] == 0u && message[10] == 0u);
    assert(memcmp(message + 11u, name, 12u) == 0);
    for (unsigned i = 7u; i < 23u; ++i) sum += message[i];
    assert(message[23] == (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu));
    assert(message[24] == 0xf7u);
    assert(projects_name_sysex_build(message, sizeof message, 0x80u, name) == 0u);
    assert(projects_name_sysex_build(message, sizeof message, 0x10u, "TOO-SHORT") == 0u);
    assert(projects_name_sysex_build(message, 24u, 0x10u, name) == 0u);
    puts("projects name SysEx: ok");
    return 0;
}
