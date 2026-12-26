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
    {
        uint8_t selected = SONICELL_SECTION_MFX1;
        assert(sonicell_section_get(selected) == SONICELL_SECTION_MFX1);
        for (unsigned button = 0; button < SONICELL_SECTION_COUNT; ++button) {
            assert(sonicell_section_select(&selected, button));
            assert(sonicell_section_get(selected) == (sonicell_section_t)button);
        }
        assert(!sonicell_section_select(&selected, 4));
        assert(selected == SONICELL_SECTION_CHORUS);
        assert(!sonicell_section_select(NULL, 0));
        assert(sonicell_section_get(0xff) == SONICELL_SECTION_MFX1);
    }

    {
        static const uint8_t addresses[4][4] = {
            {0x10,0x00,0x02,0x00},{0x10,0x00,0x08,0x00},
            {0x10,0x00,0x0a,0x00},{0x10,0x00,0x04,0x00}
        };
        uint8_t types[SONICELL_SECTION_COUNT] = {0,0,0,0};
        uint8_t msg[SONICELL_EFFECT_TYPE_MESSAGE_MAX];
        for (unsigned section=0; section<SONICELL_SECTION_COUNT; ++section) {
            uint8_t maximum = section == SONICELL_SECTION_CHORUS ? 3u : 78u;
            assert(sonicell_effect_type_build(msg,sizeof msg,0x10,section,maximum)==sizeof msg);
            assert(memcmp(msg+7,addresses[section],4u)==0);
            assert(msg[11]==maximum && msg[13]==0xf7);
            assert(sonicell_effect_type_build(msg,sizeof msg,0x10,section,(uint8_t)(maximum+1u))==0u);
            assert(sonicell_effect_type_turn(types,section,-1,msg,sizeof msg,0x10)==sizeof msg);
            assert(sonicell_effect_type_get(types,section)==maximum);
            assert(sonicell_effect_type_turn(types,section,1,msg,sizeof msg,0x10)==sizeof msg);
            assert(sonicell_effect_type_get(types,section)==0u);
            assert(memcmp(msg+7,addresses[section],4u)==0);
            assert(((unsigned)msg[7]+msg[8]+msg[9]+msg[10]+msg[11]+msg[12])%128u==0u);
        }
        assert(sonicell_effect_type_turn(types,SONICELL_SECTION_MFX1,79,msg,sizeof msg,0x10)==sizeof msg);
        assert(sonicell_effect_type_get(types,SONICELL_SECTION_MFX1)==0u);
        assert(sonicell_effect_type_turn(types,SONICELL_SECTION_CHORUS,5,msg,sizeof msg,0x10)==sizeof msg);
        assert(sonicell_effect_type_get(types,SONICELL_SECTION_CHORUS)==1u);
        assert(sonicell_effect_type_turn(types,4,1,msg,sizeof msg,0x10)==0u);
        assert(sonicell_effect_type_turn(NULL,0,1,msg,sizeof msg,0x10)==0u);
        assert(sonicell_effect_type_turn(types,0,1,msg,sizeof msg-1u,0x10)==0u);
        assert(sonicell_effect_type_build(msg,sizeof msg,0x10,4,0)==0u);
    }

    puts("SonicCell Performance source + section/type selection tests: OK");
    return 0;
}
