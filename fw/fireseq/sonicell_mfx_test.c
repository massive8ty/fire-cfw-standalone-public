#include "sonicell_mfx.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>


int main(void)
{
    uint8_t types[SONICELL_SECTION_COUNT] = {0u, 1u, 2u, 3u};
    uint8_t message[SONICELL_EFFECT_TYPE_MESSAGE_MAX];
    uint8_t sources[SONICELL_SOURCE_MESSAGES_MAX];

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

    }
    assert(sonicell_effect_type_build(message, sizeof message, 0x10u,
        SONICELL_SECTION_CHORUS, SONICELL_CHORUS_TYPE_MAX) == SONICELL_EFFECT_TYPE_MESSAGE_MAX);
    assert(sonicell_effect_type_build(message, sizeof message, 0x10u,
        SONICELL_SECTION_CHORUS, SONICELL_CHORUS_TYPE_MAX + 1u) == 0u);
    assert(sonicell_effect_type_get(NULL, SONICELL_SECTION_MFX1) == 0u);
    assert(sonicell_effect_type_get(types, SONICELL_SECTION_COUNT) == 0u);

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

    /* MFX1-3 output-page controls use independent Performance Common blocks.
       Output Level maps to the documented Dry Send byte (offset 01), then
       Chorus Send (02) and Reverb Send (03). */
    {
        static const uint8_t block[3] = {0x02u, 0x08u, 0x0au};
        static const uint8_t offset[3] = {0x01u, 0x02u, 0x03u};
        for (unsigned section = 0; section < 3u; ++section) {
            for (unsigned param = 0; param < 3u; ++param) {
                assert(sonicell_mfx_output_build(message, sizeof message, 0x10u,
                    section, (sonicell_mfx_output_param_t)param, 91u) == 14u);
                assert(message[0] == 0xf0u && message[1] == 0x41u);
                assert(message[7] == 0x10u && message[8] == 0x00u);
                assert(message[9] == block[section] && message[10] == offset[param]);
                assert(message[11] == 91u && message[13] == 0xf7u);
            }
        }
        assert(sonicell_mfx_output_build(message, sizeof message, 0x10u,
            SONICELL_SECTION_CHORUS, SONICELL_MFX_OUTPUT_LEVEL, 64u) == 0u);
        assert(sonicell_mfx_output_build(message, sizeof message, 0x10u,
            SONICELL_SECTION_MFX1, (sonicell_mfx_output_param_t)3, 64u) == 0u);
        assert(sonicell_mfx_output_build(message, sizeof message, 0x10u,
            SONICELL_SECTION_MFX1, SONICELL_MFX_OUTPUT_LEVEL, 128u) == 0u);
    }

    /* The source-routing helper remains intact for Performance initialisation. */
    assert(sonicell_mfx_sources_build(sources, sizeof sources, 0x10u) ==
        SONICELL_SOURCE_MESSAGES_MAX);
    assert(sources[0] == 0xf0u && sources[SONICELL_SOURCE_MESSAGES_MAX - 1u] == 0xf7u);
    assert(sonicell_mfx_sources_build(sources, sizeof sources - 1u, 0x10u) == 0u);
    assert(sonicell_mfx_sources_build(NULL, sizeof sources, 0x10u) == 0u);

    puts("SonicCell MFX selector-only tests: OK");
    return 0;
}
