#include "sonicell_mfx.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SONICELL_EFFECT_TYPE_REQUEST_MAX 17u

int main(void)
{
    uint8_t types[SONICELL_SECTION_COUNT] = {0u, 1u, 2u, 3u};
    uint8_t message[SONICELL_EFFECT_TYPE_MESSAGE_MAX];
    uint8_t request[SONICELL_EFFECT_TYPE_REQUEST_MAX];
    uint8_t sources[SONICELL_SOURCE_MESSAGES_MAX];
    unsigned section = 99u;
    uint8_t type = 0xffu;

    assert(SONICELL_MFX_TYPE_MAX == 65u);
    assert(SONICELL_CHORUS_TYPE_MAX == 3u);

    /* Section selection validates input and preserves the four-section mapping. */
    for (unsigned s = 0; s < SONICELL_SECTION_COUNT; ++s) {
        uint8_t selected = 0xffu;
        assert(sonicell_section_select(&selected, s));
        assert(selected == s);
        assert(sonicell_section_get(selected) == (sonicell_section_t)s);
    }
    assert(!sonicell_section_select(NULL, 0u));
    assert(!sonicell_section_select(&(uint8_t){0u}, SONICELL_SECTION_COUNT));
    assert(sonicell_section_get(SONICELL_SECTION_COUNT) == SONICELL_SECTION_MFX1);

    /* Independent MFX slots retain the full documented selector range. */
    for (unsigned s = SONICELL_SECTION_MFX1; s <= SONICELL_SECTION_MFX3; ++s) {
        assert(sonicell_effect_type_get(types, s) == types[s]);
        assert(sonicell_effect_type_build(message, sizeof message, 0x10u, s, 65u) ==
            SONICELL_EFFECT_TYPE_MESSAGE_MAX);
        assert(sonicell_effect_type_build(message, sizeof message, 0x10u, s, 66u) == 0u);
        assert(sonicell_effect_type_request_build(request, sizeof request, 0x10u, s) == sizeof request);
        /* RQ1 must request the one-byte effect-type field, not a zero-byte range. */
        assert(request[0] == 0xf0u && request[1] == 0x41u && request[2] == 0x10u);
        assert(request[5] == 0x25u && request[6] == 0x11u);
        assert(request[11] == 0u && request[12] == 0u && request[13] == 0u && request[14] == 1u);
        unsigned request_sum = 0u;
        for (unsigned i = 7u; i <= 14u; ++i) request_sum += request[i];
        assert(request[15] == (uint8_t)((128u - (request_sum & 0x7fu)) & 0x7fu));
        assert(request[16] == 0xf7u);
    }
    assert(sonicell_effect_type_build(message, sizeof message, 0x10u,
        SONICELL_SECTION_CHORUS, SONICELL_CHORUS_TYPE_MAX) == SONICELL_EFFECT_TYPE_MESSAGE_MAX);
    assert(sonicell_effect_type_build(message, sizeof message, 0x10u,
        SONICELL_SECTION_CHORUS, SONICELL_CHORUS_TYPE_MAX + 1u) == 0u);
    assert(sonicell_effect_type_get(NULL, SONICELL_SECTION_MFX1) == 0u);
    assert(sonicell_effect_type_get(types, SONICELL_SECTION_COUNT) == 0u);

    /* Response parser identifies each section and validates the DT1 checksum. */
    for (unsigned s = 0; s < SONICELL_SECTION_COUNT; ++s) {
        assert(sonicell_effect_type_build(message, sizeof message, 0x10u, s, types[s]) ==
            SONICELL_EFFECT_TYPE_MESSAGE_MAX);
        assert(sonicell_effect_type_response_parse(message, sizeof message, &section, &type));
        assert(section == s && type == types[s]);
        message[12] ^= 1u;
        assert(!sonicell_effect_type_response_parse(message, sizeof message, &section, &type));
        message[12] ^= 1u;
    }
    assert(!sonicell_effect_type_response_parse(NULL, 0u, &section, &type));

    /* Encoder turns wrap over the selector's valid range and reject bad sections. */
    memset(types, 0, sizeof types);
    assert(sonicell_effect_type_turn(types, SONICELL_SECTION_MFX1, -1,
        message, sizeof message, 0x10u) == SONICELL_EFFECT_TYPE_MESSAGE_MAX);
    assert(types[SONICELL_SECTION_MFX1] == SONICELL_MFX_TYPE_MAX);
    assert(sonicell_effect_type_turn(types, SONICELL_SECTION_MFX2, 66,
        message, sizeof message, 0x10u) == SONICELL_EFFECT_TYPE_MESSAGE_MAX);
    assert(types[SONICELL_SECTION_MFX2] == 0u);
    assert(sonicell_effect_type_turn(types, SONICELL_SECTION_COUNT, 1,
        message, sizeof message, 0x10u) == 0u);

    /* The source-routing helper remains intact for Performance initialisation. */
    assert(sonicell_mfx_sources_build(sources, sizeof sources, 0x10u) ==
        SONICELL_SOURCE_MESSAGES_MAX);
    assert(sources[0] == 0xf0u && sources[SONICELL_SOURCE_MESSAGES_MAX - 1u] == 0xf7u);
    assert(sonicell_mfx_sources_build(sources, sizeof sources - 1u, 0x10u) == 0u);
    assert(sonicell_mfx_sources_build(NULL, sizeof sources, 0x10u) == 0u);

    puts("SonicCell MFX selector-only tests: OK");
    return 0;
}
