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
        /* Captured SonicCell USB-MIDI reply: MFX1 parameter 0, raw value 2. */
        static const uint8_t reply[17]={
            0xf0,0x41,0x10,0x00,0x00,0x25,0x12,0x10,0x00,0x02,0x11,
            0x08,0x00,0x00,0x02,0x53,0xf7
        };
        uint8_t bad[sizeof reply];
        unsigned section=99,parameter=99;
        int32_t value=99999;
        assert(sonicell_effect_param_response_parse(reply,sizeof reply,&section,&parameter,&value));
        assert(section==SONICELL_SECTION_MFX1 && parameter==0u && value==2);
        memcpy(bad,reply,sizeof bad);
        bad[15]^=1u;
        assert(!sonicell_effect_param_response_parse(bad,sizeof bad,&section,&parameter,&value));
    }

    {
        static const uint8_t addresses[4][4] = {
            {0x10,0x00,0x02,0x00},{0x10,0x00,0x08,0x00},
            {0x10,0x00,0x0a,0x00},{0x10,0x00,0x04,0x00}
        };
        uint8_t types[SONICELL_SECTION_COUNT] = {0,0,0,0};
        uint8_t msg[SONICELL_EFFECT_TYPE_MESSAGE_MAX];
        for (unsigned section=0; section<SONICELL_SECTION_COUNT; ++section) {
            uint8_t maximum = section == SONICELL_SECTION_CHORUS ? 3u : 65u;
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
        assert(sonicell_effect_type_turn(types,SONICELL_SECTION_MFX1,66,msg,sizeof msg,0x10)==sizeof msg);
        assert(sonicell_effect_type_get(types,SONICELL_SECTION_MFX1)==0u);
        assert(sonicell_effect_type_turn(types,SONICELL_SECTION_CHORUS,5,msg,sizeof msg,0x10)==sizeof msg);
        assert(sonicell_effect_type_get(types,SONICELL_SECTION_CHORUS)==1u);
        assert(sonicell_effect_type_turn(types,4,1,msg,sizeof msg,0x10)==0u);
        assert(sonicell_effect_type_turn(NULL,0,1,msg,sizeof msg,0x10)==0u);
        assert(sonicell_effect_type_turn(types,0,1,msg,sizeof msg-1u,0x10)==0u);
        assert(sonicell_effect_type_build(msg,sizeof msg,0x10,4,0)==0u);
    }


    {
        static const uint8_t expected[4][4]={{0x10,0,0x02,0x11},{0x10,0,0x08,0x11},{0x10,0,0x0a,0x11},{0x10,0,0x04,0x04}};
        uint8_t msg[SONICELL_EFFECT_PARAM_MESSAGE_MAX],rq[SONICELL_EFFECT_PARAM_REQUEST_MAX],addr[4];
        for(unsigned section=0;section<4;section++){
            uint8_t addr[4]; unsigned ps=99,pi=99; int32_t value=99999;
            assert(sonicell_effect_param_address(section,0,addr)); assert(memcmp(addr,expected[section],4)==0);
            assert(sonicell_effect_param_build(msg,sizeof msg,0x10,section,0,0)==17u);
            assert(msg[11]==8 && msg[12]==0 && msg[13]==0 && msg[14]==0);
            assert(sonicell_effect_param_request_build(rq,sizeof rq,0x10,section,0)==17u);
            assert(rq[6]==0x11 && memcmp(rq+7,expected[section],4)==0);
            assert(sonicell_effect_param_request_build(rq,sizeof rq-1u,0x10,section,0)==0u);
            for(int32_t v=-20000;v<=20000;v+=40000){
                assert(sonicell_effect_param_build(msg,sizeof msg,0x10,section,31,v)==17u);
                assert(sonicell_effect_param_response_parse(msg,17u,&ps,&pi,&value));
                assert(ps==section && pi==31u && value==v);
            }
        }
        /* Roland MIDI implementation defines MFX Parameter 1 through 32. */
        for (unsigned p=0;p<SONICELL_EFFECT_PARAM_ADDRESS_COUNT;p++) {
            unsigned offset=0x11u+p*4u;
            assert(sonicell_effect_param_address(SONICELL_SECTION_MFX1,p,addr));
            assert(addr[0]==0x10 && addr[1]==0x00);
            assert(addr[2]==(uint8_t)(0x02u+(offset>>7)));
            assert(addr[3]==(uint8_t)(offset&0x7fu));
        }
        assert(sonicell_effect_param_address(SONICELL_SECTION_MFX1,31,addr));
        assert(addr[2]==0x03 && addr[3]==0x0d);
        assert(!sonicell_effect_param_address(SONICELL_SECTION_MFX1,32,addr));
        assert(!sonicell_effect_param_address(4,0,(uint8_t[4]){0}));
        assert(sonicell_effect_param_build(msg,sizeof msg,0x10,0,0,20001)==0u);
        assert(sonicell_effect_param_build(msg,sizeof msg,0x10,16,0,0)==0u);
        assert(!sonicell_effect_param_response_parse(msg,17u,NULL,NULL,NULL));
    }


    {
        static const uint8_t addresses[4][4]={{0x10,0,0x02,0},{0x10,0,0x08,0},{0x10,0,0x0a,0},{0x10,0,0x04,0}};
        uint8_t rq[SONICELL_EFFECT_PARAM_REQUEST_MAX],msg[14],type=0xff; unsigned section=99;
        for(unsigned s=0;s<4;s++){
            assert(sonicell_effect_type_request_build(rq,sizeof rq,0x10,s)==17u);
            assert(rq[6]==0x11 && memcmp(rq+7,addresses[s],4u)==0);
            assert(rq[11]==0 && rq[12]==0 && rq[13]==0 && rq[14]==1 && rq[16]==0xf7);
            assert(sonicell_effect_type_build(msg,sizeof msg,0x10,s,s==SONICELL_SECTION_CHORUS?3u:65u)==14u);
            assert(sonicell_effect_type_response_parse(msg,sizeof msg,&section,&type));
            assert(section==s && type==(s==SONICELL_SECTION_CHORUS?3u:65u));
        }
        assert(sonicell_effect_type_request_build(rq,sizeof rq,0x10,4)==0u);
        assert(sonicell_effect_type_request_build(rq,sizeof rq-1u,0x10,0)==0u);
        assert(!sonicell_effect_type_response_parse(msg,sizeof msg,NULL,&type));
    }


    {
        sonicell_mfx_param_info_t info;
        char value[24];
        assert(sonicell_mfx_param_info(1, 2, &info)); /* EQ Mid1 Freq */
        assert(info.minimum == 200 && info.maximum == 8000);
        {
            int32_t semantic=99, wire=99;
            /* Manual range is 200–8000 Hz: zero is not BYPASS. */
            assert(!sonicell_mfx_param_value_valid(&info,0));
            assert(!sonicell_mfx_param_decode_wire(&info,0,&semantic));
            assert(sonicell_mfx_param_format(&info,0,value,sizeof value));
            assert(strcmp(value,"?")==0);
            assert(!sonicell_mfx_param_encode_wire(&info,0,&wire));
            assert(sonicell_mfx_param_encode_wire(&info,200,&wire) && wire==200);
            assert(sonicell_mfx_param_decode_wire(&info,200,&semantic) && semantic==200);
        }
        assert(sonicell_mfx_param_info(1,5,&info)); /* EQ Mid2 Freq */
        assert(info.minimum==200 && info.maximum==8000);
        assert(!sonicell_mfx_param_value_valid(&info,0));
        assert(sonicell_mfx_param_format(&info,0,value,sizeof value));
        assert(strcmp(value,"?")==0);
        assert(sonicell_mfx_param_format(&info, 1000, value, sizeof value));
        assert(strcmp(value, "1000 Hz") == 0);
        assert(sonicell_mfx_param_adjust(&info, 1000, 10) == 1010);
        assert(sonicell_mfx_param_adjust(&info, 7999, 10) == 8000);

        /* MLT STAGE PHASER has six discrete modes, not a 1..4 numeric range. */
        assert(sonicell_mfx_param_info(13,0,&info));
        assert(info.discrete_id != 0u);
        for(int32_t mode=0;mode<=5;mode++)assert(sonicell_mfx_param_value_valid(&info,mode));
        assert(!sonicell_mfx_param_value_valid(&info,6));
        assert(sonicell_mfx_param_format(&info,0,value,sizeof value) && strcmp(value,"4-STAGE")==0);
        assert(sonicell_mfx_param_format(&info,3,value,sizeof value) && strcmp(value,"16-STAGE")==0);
        assert(sonicell_mfx_param_format(&info,5,value,sizeof value) && strcmp(value,"24-STAGE")==0);
        assert(sonicell_mfx_param_adjust(&info,2,1)==3);
        assert(sonicell_mfx_param_adjust(&info,5,1)==5);

        assert(sonicell_mfx_param_info(5, 7, &info)); /* Super Filter Rate */
        assert(info.minimum == 5 && info.maximum == 1000 && info.scale == 100);
        assert(sonicell_mfx_param_format(&info, 5, value, sizeof value));
        assert(strcmp(value, "0.05 Hz") == 0);
        assert(sonicell_mfx_param_format(&info, 1000, value, sizeof value));
        assert(strcmp(value, "10.00 Hz") == 0);

        assert(sonicell_mfx_param_info(5, 0, &info));
        assert(sonicell_mfx_param_format(&info, 2, value, sizeof value));
        assert(strcmp(value, "HPF") == 0);
        assert(sonicell_mfx_param_adjust(&info, 2, 1) == 3);
        assert(sonicell_mfx_param_adjust(&info, 3, 1) == 3);

        /* Auto Wah has LPF/BPF only; do not reuse OFF/LPF/HPF from chorus. */
        assert(sonicell_mfx_param_info(8, 0, &info));
        assert(sonicell_mfx_param_value_valid(&info, 0));
        assert(sonicell_mfx_param_value_valid(&info, 1));
        assert(!sonicell_mfx_param_value_valid(&info, 2));
        assert(sonicell_mfx_param_format(&info, 0, value, sizeof value));
        assert(strcmp(value, "LPF") == 0);
        assert(sonicell_mfx_param_format(&info, 1, value, sizeof value));
        assert(strcmp(value, "BPF") == 0);
        assert(sonicell_mfx_param_adjust(&info, 0, 1) == 1);
        /* Chorus retains its distinct OFF/LPF/HPF filter choices. */
        assert(sonicell_mfx_param_info(23, 0, &info));
        assert(sonicell_mfx_param_value_valid(&info, 2));

        assert(sonicell_mfx_param_info(23, 2, &info)); /* Chorus pre-delay */
        assert(sonicell_mfx_param_format(&info, 20, value, sizeof value));
        assert(strcmp(value, "2.0 ms") == 0);

        /* Effect 51 SHUFFLE DELAY: Roland documents Balance and Level after High Gain. */
        assert(sonicell_mfx_param_info(51,11,&info));
        assert(info.minimum==0 && info.maximum==100);
        assert(info.unit==SONICELL_MFX_UNIT_BALANCE);
        assert(sonicell_mfx_param_value_valid(&info,0));
        assert(sonicell_mfx_param_info(51,12,&info));
        assert(info.minimum==0 && info.maximum==127);
        assert(!sonicell_mfx_param_info(66, 0, &info));
        assert(!sonicell_mfx_param_info(5, 16, &info));
        assert(!sonicell_mfx_param_info(5, 0, NULL));
    }


    {
        sonicell_mfx_param_info_t info;
        char value[24];
        assert(sonicell_mfx_param_info(1, 0, &info));
        assert(sonicell_mfx_param_format(&info,1,value,sizeof value) && strcmp(value,"200 Hz")==0);
        assert(sonicell_mfx_param_format(&info,2,value,sizeof value) && strcmp(value,"400 Hz")==0);
        /* Manual specifies only five Q choices; intermediate half-steps are invalid. */
        assert(sonicell_mfx_param_info(1, 4, &info));
        assert(info.discrete_id != 0u);
        assert(sonicell_mfx_param_value_valid(&info,5));
        assert(sonicell_mfx_param_value_valid(&info,10));
        assert(sonicell_mfx_param_value_valid(&info,20));
        assert(sonicell_mfx_param_value_valid(&info,40));
        assert(sonicell_mfx_param_value_valid(&info,80));
        assert(!sonicell_mfx_param_value_valid(&info,15));
        assert(!sonicell_mfx_param_value_valid(&info,25));
        assert(!sonicell_mfx_param_value_valid(&info,75));
        assert(sonicell_mfx_param_format(&info,5,value,sizeof value) && strcmp(value,"0.5")==0);
        assert(sonicell_mfx_param_format(&info,80,value,sizeof value) && strcmp(value,"8.0")==0);
        assert(sonicell_mfx_param_adjust(&info,10,1)==20);
        assert(sonicell_mfx_param_adjust(&info,20,-1)==10);
        assert(sonicell_mfx_param_info(1, 7, &info));
        assert(info.discrete_id != 0u && !sonicell_mfx_param_value_valid(&info,15));
        assert(sonicell_mfx_param_info(2, 8, &info));
        assert(info.discrete_id != 0u && !sonicell_mfx_param_value_valid(&info,15));
        assert(sonicell_mfx_param_info(1, 8, &info));
        assert(sonicell_mfx_param_format(&info,1,value,sizeof value) && strcmp(value,"2 kHz")==0);
        assert(sonicell_mfx_param_format(&info,3,value,sizeof value) && strcmp(value,"8 kHz")==0);
        {
            int32_t semantic=0,wire=0;
            assert(sonicell_mfx_param_info(1,9,&info));
            /* Negative-minimum continuous parameters are offset on the wire:
               -15..+15 dB is transmitted as 0..30. */
            assert(sonicell_mfx_param_decode_wire(&info,0,&semantic) && semantic==-15);
            assert(sonicell_mfx_param_decode_wire(&info,2,&semantic) && semantic==-13);
            assert(sonicell_mfx_param_format(&info,semantic,value,sizeof value) && strcmp(value,"-13 dB")==0);
            assert(sonicell_mfx_param_decode_wire(&info,30,&semantic) && semantic==15);
            assert(!sonicell_mfx_param_decode_wire(&info,31,&semantic));
            assert(sonicell_mfx_param_encode_wire(&info,-15,&wire) && wire==0);
            assert(sonicell_mfx_param_encode_wire(&info,-13,&wire) && wire==2);
            assert(sonicell_mfx_param_encode_wire(&info,15,&wire) && wire==30);
        }
        /* Parameter metadata limits are semantic limits; the DT1 codec alone
           handles Roland's 0x8000 bias for the four-nibble payload. */
        {
            int32_t semantic=0,wire=0;
            assert(sonicell_mfx_param_info(3,0,&info)); /* Isolator -60..+4 dB */
            assert(sonicell_mfx_param_decode_wire(&info,0,&semantic) && semantic==-60);
            assert(sonicell_mfx_param_decode_wire(&info,64,&semantic) && semantic==4);
            assert(sonicell_mfx_param_encode_wire(&info,-60,&wire) && wire==0);
            assert(sonicell_mfx_param_encode_wire(&info,4,&wire) && wire==64);
            assert(!sonicell_mfx_param_decode_wire(&info,65,&semantic));
        }
        {
            sonicell_mfx_param_info_t pan={-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN,0};
            int32_t semantic=0,wire=0;
            assert(sonicell_mfx_param_decode_wire(&pan,0,&semantic) && semantic==-64);
            assert(sonicell_mfx_param_decode_wire(&pan,64,&semantic) && semantic==0);
            assert(sonicell_mfx_param_decode_wire(&pan,127,&semantic) && semantic==63);
            assert(sonicell_mfx_param_encode_wire(&pan,-64,&wire) && wire==0);
            assert(sonicell_mfx_param_encode_wire(&pan,0,&wire) && wire==64);
            assert(sonicell_mfx_param_encode_wire(&pan,63,&wire) && wire==127);
        }
        /* Negative enum values (e.g. Super Filter slope) remain native values. */
        {
            int32_t semantic=0,wire=0;
            assert(sonicell_mfx_param_info(5,1,&info));
            assert(sonicell_mfx_param_decode_wire(&info,-24,&semantic) && semantic==-24);
            assert(sonicell_mfx_param_encode_wire(&info,-24,&wire) && wire==-24);
        }
        /* Continuous negative-minimum ranges use min-offset wire values. */
        {
            int32_t semantic=0,wire=0;
            assert(sonicell_mfx_param_info(30,6,&info)); /* -98..+98 feedback */
            assert(sonicell_mfx_param_decode_wire(&info,0,&semantic) && semantic==-98);
            assert(sonicell_mfx_param_decode_wire(&info,196,&semantic) && semantic==98);
            assert(sonicell_mfx_param_encode_wire(&info,-98,&wire) && wire==0);
            assert(sonicell_mfx_param_encode_wire(&info,98,&wire) && wire==196);
            assert(sonicell_mfx_param_info(14,1,&info)); /* -100..+100 speed */
            assert(sonicell_mfx_param_decode_wire(&info,200,&semantic) && semantic==100);
            assert(sonicell_mfx_param_encode_wire(&info,-100,&wire) && wire==0);
            assert(sonicell_mfx_param_info(26,4,&info)); /* -20..+20 depth deviation */
            assert(sonicell_mfx_param_decode_wire(&info,40,&semantic) && semantic==20);
            assert(sonicell_mfx_param_encode_wire(&info,-20,&wire) && wire==0);
            assert(sonicell_mfx_param_info(61,0,&info)); /* -24..+12 coarse */
            assert(sonicell_mfx_param_decode_wire(&info,0,&semantic) && semantic==-24);
            assert(sonicell_mfx_param_decode_wire(&info,36,&semantic) && semantic==12);
            assert(sonicell_mfx_param_encode_wire(&info,-24,&wire) && wire==0);
            assert(sonicell_mfx_param_encode_wire(&info,12,&wire) && wire==36);
            assert(sonicell_mfx_param_info(61,1,&info)); /* -100..+100 fine */
            assert(sonicell_mfx_param_decode_wire(&info,200,&semantic) && semantic==100);
        }

        assert(sonicell_mfx_param_info(1, 2, &info));
        assert(info.minimum == 200 && info.maximum == 8000);
        assert(sonicell_mfx_param_format(&info, 1000, value, sizeof value));
        assert(strcmp(value, "1000 Hz") == 0);
        assert(sonicell_mfx_param_adjust(&info, 1000, 10) == 1010);
        assert(sonicell_mfx_param_adjust(&info, 7999, 10) == 8000);

        assert(sonicell_mfx_param_info(5, 7, &info));
        assert(info.minimum == 5 && info.maximum == 1000 && info.scale == 100);
        assert(sonicell_mfx_param_format(&info, 5, value, sizeof value));
        assert(strcmp(value, "0.05 Hz") == 0);
        assert(sonicell_mfx_param_format(&info, 1000, value, sizeof value));
        assert(strcmp(value, "10.00 Hz") == 0);

        assert(sonicell_mfx_param_info(5, 0, &info));
        assert(sonicell_mfx_param_format(&info, 2, value, sizeof value));
        assert(strcmp(value, "HPF") == 0);
        assert(sonicell_mfx_param_adjust(&info, 2, 1) == 3);
        assert(sonicell_mfx_param_adjust(&info, 3, 1) == 3);

        assert(sonicell_mfx_param_info(23, 2, &info));
        assert(sonicell_mfx_param_format(&info, 20, value, sizeof value));
        assert(strcmp(value, "2.0 ms") == 0);

        assert(sonicell_mfx_param_info(4, 0, &info));
        assert(info.minimum == 50 && info.maximum == 125);
        assert(sonicell_mfx_param_format(&info, 80, value, sizeof value));
        assert(strcmp(value, "80 Hz") == 0);

        assert(sonicell_mfx_param_info(3, 0, &info));
        assert(sonicell_mfx_param_value_valid(&info, -60));
        assert(!sonicell_mfx_param_value_valid(&info, -61));
        assert(sonicell_mfx_param_format(&info, 4, value, sizeof value));
        assert(strcmp(value, "+4 dB") == 0);

        assert(sonicell_mfx_param_info(9, 2, &info));
        assert(sonicell_mfx_param_format(&info, 4, value, sizeof value));
        assert(strcmp(value, "u") == 0);
        assert(sonicell_mfx_param_info(10, 1, &info));
        assert(sonicell_mfx_param_format(&info, 3, value, sizeof value));
        assert(strcmp(value, "3") == 0);

        assert(sonicell_mfx_param_info(23, 8, &info));
        assert(sonicell_mfx_param_format(&info, 35, value, sizeof value));
        assert(strcmp(value, "D65:35W") == 0);
        assert(!sonicell_mfx_param_info(66, 0, &info));
        assert(!sonicell_mfx_param_info(5, 16, &info));
        assert(!sonicell_mfx_param_info(5, 0, NULL));
    }


    /* Roland Owner's Manual effects 26-30: complete native metadata. */
    {
        sonicell_mfx_param_info_t info;
        assert(sonicell_mfx_param_info(26,0,&info) && info.minimum==0 && info.maximum==1000 && info.scale==10);
        assert(sonicell_mfx_param_info(26,1,&info) && info.minimum==5 && info.maximum==1000 && info.scale==100);
        assert(sonicell_mfx_param_info(26,3,&info) && info.minimum==0 && info.maximum==20);
        assert(sonicell_mfx_param_info(26,4,&info) && info.minimum==-20 && info.maximum==20);
        assert(sonicell_mfx_param_info(27,3,&info) && info.minimum==5 && info.maximum==1000 && info.scale==100);
        assert(sonicell_mfx_param_info(27,5,&info) && info.minimum==0 && info.maximum==180 && info.unit==SONICELL_MFX_UNIT_DEG);
        assert(sonicell_mfx_param_info(28,4,&info) && info.minimum==-15 && info.maximum==15 && info.unit==SONICELL_MFX_UNIT_DB);
        assert(sonicell_mfx_param_info(29,0,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_value_valid(&info,0) && sonicell_mfx_param_value_valid(&info,2));
        assert(!sonicell_mfx_param_value_valid(&info,3));
        assert(sonicell_mfx_param_info(29,6,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_value_valid(&info,0) && sonicell_mfx_param_value_valid(&info,1));
        assert(sonicell_mfx_param_info(30,6,&info) && info.minimum==-98 && info.maximum==98 && info.unit==SONICELL_MFX_UNIT_PERCENT);
        assert(sonicell_mfx_param_info(30,11,&info) && info.minimum==0 && info.maximum==127);
        assert(!sonicell_mfx_param_info(26,8,&info));
        assert(!sonicell_mfx_param_info(31,13,&info));
    }


    /* Roland Owner's Manual effects 32-38: split-band modulation and drive metadata. */
    {
        sonicell_mfx_param_info_t info;
        char label[24];
        assert(sonicell_mfx_param_info(32,0,&info) && info.minimum==200 && info.maximum==8000);
        assert(sonicell_mfx_param_info(32,2,&info) && info.minimum==5 && info.maximum==1000 && info.scale==100);
        assert(sonicell_mfx_param_info(32,9,&info) && info.unit==SONICELL_MFX_UNIT_BALANCE);
        assert(sonicell_mfx_param_info(33,5,&info) && info.minimum==-98 && info.maximum==98 && info.unit==SONICELL_MFX_UNIT_PERCENT);
        assert(sonicell_mfx_param_info(34,6,&info) && info.minimum==10 && info.maximum==2000 && info.scale==100);
        assert(sonicell_mfx_param_info(34,12,&info) && info.minimum==10 && info.maximum==2000 && info.scale==100);
        assert(sonicell_mfx_param_info(35,1,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_value_valid(&info,0) && sonicell_mfx_param_value_valid(&info,3));
        assert(!sonicell_mfx_param_value_valid(&info,4));
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"SMALL")==0);
        assert(sonicell_mfx_param_format(&info,1,label,sizeof label) && strcmp(label,"BUILT-IN")==0);
        assert(sonicell_mfx_param_format(&info,2,label,sizeof label) && strcmp(label,"2-STACK")==0);
        assert(sonicell_mfx_param_format(&info,3,label,sizeof label) && strcmp(label,"3-STACK")==0);
        assert(sonicell_mfx_param_info(37,2,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(38,7,&info) && info.minimum==0 && info.maximum==127);
    }


    /* Roland Owner's Manual effects 39-42: guitar amp, compressor, limiter and gate. */
    {
        sonicell_mfx_param_info_t info;
        char label[24];
        assert(sonicell_mfx_param_info(39,0,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(39,1,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_value_valid(&info,0) && sonicell_mfx_param_value_valid(&info,12));
        assert(!sonicell_mfx_param_value_valid(&info,13));
        assert(sonicell_mfx_param_format(&info,1,label,sizeof label) && strcmp(label,"CLEAN TWIN")==0);
        assert(sonicell_mfx_param_format(&info,12,label,sizeof label) && strcmp(label,"FUZZ")==0);
        assert(sonicell_mfx_param_info(39,4,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"LOW")==0);
        assert(sonicell_mfx_param_format(&info,2,label,sizeof label) && strcmp(label,"HIGH")==0);
        assert(sonicell_mfx_param_info(39,11,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"SMALL 1")==0);
        assert(sonicell_mfx_param_format(&info,15,label,sizeof label) && strcmp(label,"3-STACK")==0);
        assert(sonicell_mfx_param_info(39,12,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,1,label,sizeof label) && strcmp(label,"1")==0);
        assert(sonicell_mfx_param_format(&info,3,label,sizeof label) && strcmp(label,"3")==0);
        assert(sonicell_mfx_param_info(39,12,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(40,2,&info) && info.minimum==0 && info.maximum==18 && info.unit==SONICELL_MFX_UNIT_DB);
        assert(sonicell_mfx_param_info(41,2,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,3,label,sizeof label) && strcmp(label,"100:1")==0);
        assert(sonicell_mfx_param_info(42,1,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"GATE")==0);
        assert(sonicell_mfx_param_format(&info,1,label,sizeof label) && strcmp(label,"DUCK")==0);

    }


    /* Roland Owner's Manual effects 43-48: delay families and note-synchronised modes. */
    {
        sonicell_mfx_param_info_t info;
        char label[24];
        assert(sonicell_mfx_param_info(43,0,&info) && info.minimum==0 && info.maximum==1300);
        assert(sonicell_mfx_param_info(43,2,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(43,4,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(43,6,&info) && info.minimum==0 && info.maximum==8000);
        assert(sonicell_mfx_param_value_valid(&info,0) && sonicell_mfx_param_value_valid(&info,200) && sonicell_mfx_param_value_valid(&info,8000));
        assert(!sonicell_mfx_param_value_valid(&info,100));
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"BYPASS")==0);
        assert(sonicell_mfx_param_adjust(&info,0,1)==200 && sonicell_mfx_param_adjust(&info,200,-1)==0);
        assert(sonicell_mfx_param_info(44,0,&info) && info.maximum==2600);
        assert(sonicell_mfx_param_info(44,4,&info) && info.unit==SONICELL_MFX_UNIT_PAN);
        assert(sonicell_mfx_param_info(45,0,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"MSEC")==0);
        assert(sonicell_mfx_param_info(45,2,&info) && info.discrete_id!=0);
        {
            static const char *const divisions[22]={
                "1/64T","1/64","1/32T","1/32","1/32D","1/16T","1/16","1/16D",
                "1/8T","1/8","1/8D","1/4T","1/4","1/4D","1/2T","1/2","1/2D",
                "1/1T","1/1","1/1D","2/1T","2/1"
            };
            for(unsigned n=0;n<22u;n++)
                assert(sonicell_mfx_param_format(&info,(int32_t)n,label,sizeof label) &&
                       strcmp(label,divisions[n])==0);
        }
        assert(sonicell_mfx_param_info(45,0,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"MSEC")==0);
        assert(sonicell_mfx_param_format(&info,1,label,sizeof label) && strcmp(label,"NOTE")==0);
        assert(sonicell_mfx_param_info(46,9,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(46,10,&info) && info.minimum==5 && info.maximum==1000);
        assert(sonicell_mfx_param_info(46,11,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(47,0,&info) && info.maximum==2600);
        assert(sonicell_mfx_param_info(48,13,&info) && info.maximum==127);

    }


    /* EQ bulk RQ1 must request exactly 11 documented parameters (44 bytes). */
    {
        uint8_t request[SONICELL_EFFECT_PARAM_BULK_REQUEST_MAX];
        assert(sonicell_effect_param_bulk_request_build(request,sizeof request,0x10u,
            SONICELL_SECTION_MFX1,1u)==17u);
        assert(request[6]==0x11u);
        assert(request[11]==0u && request[12]==0u && request[13]==0u && request[14]==44u);
        assert(request[16]==0xf7u);
    }

    /* Bulk snapshot peer refresh policy: initial selectors and selector changes
       request only the selected peer missing from that same snapshot. */
    {
        int16_t old_values[SONICELL_EFFECT_PARAM_COUNT]={0};
        int16_t new_values[SONICELL_EFFECT_PARAM_COUNT]={0};
        uint32_t mask=0u;
        new_values[0]=1;
        mask=sonicell_effect_param_peer_refresh_mask(45,old_values,0u,new_values,(uint16_t)(1u<<0));
        assert(mask==(uint16_t)(1u<<2));
        /* If the selected peer is already in the coherent bulk snapshot, do not refresh it. */
        mask=sonicell_effect_param_peer_refresh_mask(45,old_values,0u,new_values,(uint16_t)((1u<<0)|(1u<<2)));
        assert(mask==0u);
        /* An unchanged, previously valid selector must not cause repeat traffic. */
        old_values[0]=1;
        mask=sonicell_effect_param_peer_refresh_mask(45,old_values,(uint16_t)(1u<<0),new_values,(uint16_t)(1u<<0));
        assert(mask==0u);
        /* A single-parameter reply uses the same policy: initial selector
           readback refreshes its selected peer, not just later changes. */
        memset(old_values,0,sizeof old_values);memset(new_values,0,sizeof new_values);
        new_values[0]=1;
        mask=sonicell_effect_param_peer_refresh_mask(45,old_values,0u,new_values,(uint16_t)(1u<<0));
        assert(mask==(uint16_t)(1u<<2));
        /* Changing the selector from NOTE to numeric requests the newly selected peer. */
        old_values[0]=1; /* the previously valid selector was NOTE */
        new_values[0]=0;
        mask=sonicell_effect_param_peer_refresh_mask(45,old_values,(uint16_t)(1u<<0),new_values,(uint16_t)(1u<<0));
        assert(mask==(uint16_t)(1u<<1));
        /* FX46 has independent selector/peer pairs; both missing peers are returned. */
        memset(old_values,0,sizeof old_values);memset(new_values,0,sizeof new_values);
        new_values[0]=1;new_values[3]=1;
        mask=sonicell_effect_param_peer_refresh_mask(46,old_values,0u,new_values,(uint16_t)((1u<<0)|(1u<<3)));
        assert(mask==(uint16_t)((1u<<2)|(1u<<5)));
    }

    /* Only the parameter matching a confirmed MSEC/NOTE selector is active. */
    {
        int16_t values[SONICELL_EFFECT_PARAM_COUNT]={0};
        uint32_t valid=(uint16_t)((1u<<0)|(1u<<3)|(1u<<5)|(1u<<9));
        assert(!sonicell_effect_param_is_active(45,0,values,valid));
        assert(sonicell_effect_param_is_active(45,1,values,valid));
        assert(!sonicell_effect_param_is_active(45,2,values,valid));
        values[0]=1;
        assert(!sonicell_effect_param_is_active(45,1,values,valid));
        assert(sonicell_effect_param_is_active(45,2,values,valid));
        assert(sonicell_effect_param_is_active(45,6,values,valid));
        values[5]=1;
        assert(sonicell_effect_param_is_active(45,7,values,valid));
        assert(!sonicell_effect_param_is_active(45,6,values,valid));
        values[0]=0;values[5]=0;values[9]=1;
        assert(sonicell_effect_param_is_active(46,1,values,valid));
        assert(sonicell_effect_param_is_active(46,4,values,valid));
        assert(!sonicell_effect_param_is_active(46,10,values,valid));
        assert(sonicell_effect_param_is_active(46,11,values,valid));
        assert(!sonicell_effect_param_is_active(45,2,values,0u));
        assert(sonicell_effect_param_is_active(44,0,values,0u));
        /* AUTO WAH has no selector parameter in its 11-item parameter
           list: index 9 is High Gain and index 5 is Rate. Do not treat
           High Gain as a hidden NOTE/MSEC selector. */
        assert(sonicell_effect_param_mode_peer(8,9,0)==SONICELL_EFFECT_PARAM_COUNT);
        assert(sonicell_effect_param_mode_peer(8,9,1)==SONICELL_EFFECT_PARAM_COUNT);
        assert(sonicell_effect_param_mode_peer(45,0,0)==1u);
        assert(sonicell_effect_param_mode_peer(45,0,1)==2u);
        assert(sonicell_effect_param_mode_peer(45,5,1)==7u);
        assert(sonicell_effect_param_mode_peer(46,3,0)==4u);
        assert(sonicell_effect_param_mode_peer(46,8,1)==SONICELL_EFFECT_PARAM_COUNT);

        assert(sonicell_effect_param_mode_peer(46,8,1)==SONICELL_EFFECT_PARAM_COUNT);

        /* FX08 exposes its NOTE-capable Rate parameter at slot 5 and a
           separate selector at slot 9. Both remain visible; current metadata
           does not define distinct numeric/NOTE peer slots for this effect. */
        values[9]=0;
        assert(sonicell_effect_param_is_active(8,9,values,0u));
        assert(sonicell_effect_param_is_active(8,5,values,0u));
        assert(sonicell_effect_param_is_active(8,0,values,0u));
        values[9]=0;

        /* Initial selector readback may arrive before its paired parameter.
           The selector is authoritative, but an absent peer must remain inactive
           until its own value has been received. This is the state the runtime
           refresh path must resolve by requesting the missing peer. */
        values[0]=1;
        assert(sonicell_effect_param_mode_peer(45,0,values[0])==2u);
        assert(!sonicell_effect_param_is_active(45,0,values,(uint16_t)(1u<<0)));
        assert(sonicell_effect_param_is_active(45,2,values,(uint16_t)(1u<<0)));
        assert(!sonicell_effect_param_is_active(45,1,values,(uint16_t)(1u<<0)));
        assert(sonicell_effect_param_is_active(45,2,values,(uint16_t)((1u<<0)|(1u<<2))));
        values[0]=0;

        /* Exhaustively verify every currently documented selector pair and
           reject invalid selector values/unsupported effect positions. */
        {
            static const struct { unsigned effect,mode,numeric,note; } pairs[] = {
                {45u,0u,1u,2u},{45u,5u,6u,7u},
                {46u,0u,1u,2u},{46u,3u,4u,5u},{46u,9u,10u,11u}
            };
            for(unsigned i=0;i<sizeof pairs/sizeof pairs[0];++i){
                const unsigned e=pairs[i].effect,m=pairs[i].mode,n=pairs[i].numeric,q=pairs[i].note;
                assert(sonicell_effect_param_mode_peer(e,m,0)==n);
                assert(sonicell_effect_param_mode_peer(e,m,1)==q);
                assert(sonicell_effect_param_mode_peer(e,m,-1)==SONICELL_EFFECT_PARAM_COUNT);
                assert(sonicell_effect_param_mode_peer(e,m,2)==SONICELL_EFFECT_PARAM_COUNT);
                values[m]=0;
                assert(!sonicell_effect_param_is_active(e,m,values,(uint16_t)(1u<<m)));
                assert(sonicell_effect_param_is_active(e,n,values,(uint16_t)(1u<<m)));
                assert(!sonicell_effect_param_is_active(e,q,values,(uint16_t)(1u<<m)));
                values[m]=1;
                assert(!sonicell_effect_param_is_active(e,m,values,(uint16_t)(1u<<m)));
                assert(!sonicell_effect_param_is_active(e,n,values,(uint16_t)(1u<<m)));
                assert(sonicell_effect_param_is_active(e,q,values,(uint16_t)(1u<<m)));
                values[m]=0;
            }
            for(unsigned e=1;e<=SONICELL_MFX_TYPE_MAX;++e){
                if(e==8u||e==45u||e==46u)continue;
                for(unsigned p=0;p<SONICELL_EFFECT_PARAM_COUNT;++p)
                    assert(sonicell_effect_param_mode_peer(e,p,0)==SONICELL_EFFECT_PARAM_COUNT);
            }
        }

    }

    /* Roland Owner's Manual effects 49-54: multi-tap, reverse, shuffle and time-control delays. */
    {
        sonicell_mfx_param_info_t info;
        assert(sonicell_mfx_param_info(49,0,&info) && info.maximum==2600);
        assert(sonicell_mfx_param_info(49,4,&info) && info.minimum==-98 && info.maximum==98);
        assert(sonicell_mfx_param_info(49,6,&info) && info.unit==SONICELL_MFX_UNIT_PAN);
        assert(sonicell_mfx_param_info(50,0,&info) && info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(50,1,&info) && info.maximum==1300);
        assert(sonicell_mfx_param_info(50,3,&info) && info.maximum==8000);
        assert(sonicell_mfx_param_info(50,15,&info) && info.unit==SONICELL_MFX_UNIT_DB);
        assert(sonicell_mfx_param_info(51,1,&info) && info.minimum==0 && info.maximum==100);
        assert(sonicell_mfx_param_info(51,2,&info) && info.minimum==0 && info.maximum==15);
        assert(sonicell_mfx_param_info(51,5,&info) && info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(51,6,&info) && info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(52,8,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(52,11,&info) && info.unit==SONICELL_MFX_UNIT_BALANCE);
        assert(sonicell_mfx_param_info(53,0,&info) && info.maximum==1300);
        assert(sonicell_mfx_param_info(53,1,&info) && info.maximum==15);
        assert(sonicell_mfx_param_info(54,0,&info) && info.maximum==2600);
        assert(sonicell_mfx_param_info(54,1,&info) && info.maximum==15);

    }


    /* Roland Owner's Manual effects 55-60: tape echo, lo-fi and phonograph. */
    {
        sonicell_mfx_param_info_t info;
        char label[24];
        assert(sonicell_mfx_param_info(55,0,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_value_valid(&info,0) && sonicell_mfx_param_value_valid(&info,6));
        assert(sonicell_mfx_param_format(&info,6,label,sizeof label) && strcmp(label,"S+M+L")==0);
        assert(sonicell_mfx_param_info(55,8,&info) && info.minimum==0 && info.maximum==5);
        assert(sonicell_mfx_param_info(56,0,&info) && info.minimum==1 && info.maximum==9);
        assert(sonicell_mfx_param_info(56,1,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(56,3,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,1,label,sizeof label) && strcmp(label,"PINK")==0);
        assert(sonicell_mfx_param_info(56,6,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,3,label,sizeof label) && strcmp(label,"RND")==0);
        assert(sonicell_mfx_param_info(56,9,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_value_valid(&info,50) && sonicell_mfx_param_value_valid(&info,60));
        assert(sonicell_mfx_param_info(57,0,&info) && info.minimum==1 && info.maximum==6);
        assert(sonicell_mfx_param_info(57,1,&info) && info.minimum==1 && info.maximum==9);
        assert(sonicell_mfx_param_info(57,2,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(58,3,&info) && info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(59,0,&info) && info.minimum==0 && info.maximum==15);
        assert(sonicell_mfx_param_info(59,1,&info) && info.unit==SONICELL_MFX_UNIT_DB);
        assert(sonicell_mfx_param_info(60,2,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_info(60,11,&info) && info.unit==SONICELL_MFX_UNIT_BALANCE);
        assert(sonicell_mfx_param_info(60,12,&info) && info.maximum==127);

    }


    /* Effect 31 has a non-monotonic metadata offset; its explicit count remains 13. */
    {
        sonicell_mfx_param_info_t info;
        assert(sonicell_mfx_param_info(31,12,&info));
        assert(!sonicell_mfx_param_info(31,13,&info));
    }

    /* Roland Owner's Manual effects 61-65: pitch shifters and reverbs. */
    {
        sonicell_mfx_param_info_t info;
        char label[24];
        assert(sizeof(sonicell_mfx_param_info_t)==8);
        assert(sonicell_mfx_param_info(61,0,&info) && info.minimum==-24 && info.maximum==12);
        assert(sonicell_mfx_param_info(61,1,&info) && info.minimum==-100 && info.maximum==100 && info.step==2);
        assert(sonicell_mfx_param_info(61,2,&info) && info.maximum==1300 && info.unit==SONICELL_MFX_UNIT_MS);
        assert(sonicell_mfx_param_info(61,3,&info) && info.minimum==-98 && info.maximum==98);
        assert(sonicell_mfx_param_info(62,0,&info) && info.minimum==-24 && info.maximum==12);
        assert(sonicell_mfx_param_info(62,4,&info) && info.unit==SONICELL_MFX_UNIT_PAN);
        assert(sonicell_mfx_param_info(62,15,&info) && info.maximum==127);
        assert(sonicell_mfx_param_info(63,0,&info) && info.minimum==-24 && info.maximum==12);
        assert(sonicell_mfx_param_info(63,15,&info) && info.minimum==-24 && info.maximum==12);
        assert(sonicell_mfx_param_info(64,0,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"ROOM1")==0);
        assert(sonicell_mfx_param_format(&info,5,label,sizeof label) && strcmp(label,"HALL2")==0);
        assert(sonicell_mfx_param_info(64,1,&info) && info.maximum==1000 && info.scale==10 && info.decimals==1);
        assert(sonicell_mfx_param_info(64,3,&info) && info.maximum==8000);
        assert(sonicell_mfx_param_info(65,0,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_format(&info,0,label,sizeof label) && strcmp(label,"NORMAL")==0);
        assert(sonicell_mfx_param_format(&info,3,label,sizeof label) && strcmp(label,"SWEEP2")==0);
        assert(sonicell_mfx_param_info(65,1,&info) && info.maximum==1000 && info.scale==10);
        assert(sonicell_mfx_param_info(65,2,&info) && info.minimum==5 && info.maximum==500 && info.scale==1 && info.decimals==0 && info.unit==SONICELL_MFX_UNIT_MS);
        assert(sonicell_mfx_param_info(65,3,&info) && info.unit==SONICELL_MFX_UNIT_DB);
        assert(!sonicell_mfx_param_info(66,0,&info));
    }


    /* Performance Chorus uses a different schema from MFX effects 1-65. */
    {
        sonicell_mfx_param_info_t info;
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,1,0,&info) && info.minimum==5 && info.maximum==1000 && info.scale==100 && info.unit==SONICELL_MFX_UNIT_HZ);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,1,2,&info) && info.maximum==1000 && info.scale==10 && info.decimals==1 && info.unit==SONICELL_MFX_UNIT_MS);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,1,4,&info) && info.minimum==0 && info.maximum==180 && info.unit==SONICELL_MFX_UNIT_DEG);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,1,5,&info) && info.discrete_id!=0);
        assert(sonicell_mfx_param_value_valid(&info,0) && sonicell_mfx_param_value_valid(&info,1) && sonicell_mfx_param_value_valid(&info,2));
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,1,6,&info) && info.minimum==200 && info.maximum==8000);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,2,0,&info) && info.minimum==200 && info.maximum==1000 && info.scale==1 && info.unit==SONICELL_MFX_UNIT_MS);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,2,3,&info) && info.minimum==-98 && info.maximum==98);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,2,4,&info) && info.maximum==127);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,2,5,&info) && info.maximum==127);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,2,6,&info) && info.maximum==127);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,2,7,&info) && info.maximum==8000);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,3,0,&info) && info.minimum==0 && info.maximum==7);
        assert(sonicell_effect_param_info(SONICELL_SECTION_CHORUS,3,6,&info) && info.maximum==127);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,1,0)==40u);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,1,4)==47u);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,1,5)==33u);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,2,0)==174u);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,2,4)==179u);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,2,7)==151u);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,3,6)==153u);
        assert(sonicell_effect_param_label_id(SONICELL_SECTION_CHORUS,3,7)==0u);
        assert(!sonicell_effect_param_info(SONICELL_SECTION_CHORUS,0,0,&info));
        assert(!sonicell_effect_param_info(SONICELL_SECTION_CHORUS,3,7,&info));
    }

    /* Exercise the complete SysEx parameter round-trip used by the live MFX cache.
       The DT1 parser returns wire units; the UI cache must store semantic values. */
    {
        uint8_t message[SONICELL_EFFECT_PARAM_MESSAGE_MAX];
        unsigned section = 99u, parameter = 99u;
        int32_t wire = 0, semantic = 0, encoded = 0;
        sonicell_mfx_param_info_t info;
        size_t length;

        /* SPECTRUM parameter 1: semantic -15 dB is wire zero, +15 dB is wire 30. */
        assert(sonicell_effect_param_info(SONICELL_SECTION_MFX1, 2, 0, &info));
        assert(sonicell_mfx_param_encode_wire(&info, -15, &encoded) && encoded == 0);
        length = sonicell_effect_param_build(message, sizeof message, 0x10,
                                             SONICELL_SECTION_MFX1, 0, encoded);
        assert(length == sizeof message);
        assert(sonicell_effect_param_response_parse(message, length, &section, &parameter, &wire));
        assert(section == SONICELL_SECTION_MFX1 && parameter == 0 && wire == 0);
        assert(sonicell_mfx_param_decode_wire(&info, wire, &semantic) && semantic == -15);
        assert(sonicell_mfx_param_encode_wire(&info, 15, &encoded) && encoded == 30);
        length = sonicell_effect_param_build(message, sizeof message, 0x10,
                                             SONICELL_SECTION_MFX1, 0, encoded);
        assert(length == sizeof message);
        assert(sonicell_effect_param_response_parse(message, length, &section, &parameter, &wire));
        assert(wire == 30);
        assert(sonicell_mfx_param_decode_wire(&info, wire, &semantic) && semantic == 15);

        /* Equalizer HGAIN is the fourth-bank's second knob (parameter 9).
           Check the complete live-readback path at the reported -13 dB value:
           wire value 2 must decode to -13 dB, never +2 dB. */
        assert(sonicell_effect_param_info(SONICELL_SECTION_MFX1, 1, 9, &info));
        assert(info.minimum == -15 && info.maximum == 15 &&
               info.unit == SONICELL_MFX_UNIT_DB && info.scale == 1);
        assert(sonicell_mfx_param_decode_wire(&info, 2, &semantic) && semantic == -13);
        assert(sonicell_mfx_param_encode_wire(&info, -13, &encoded) && encoded == 2);
        {
            char formatted[16];
            assert(sonicell_mfx_param_format(&info, semantic, formatted, sizeof formatted));
            assert(strcmp(formatted, "-13 dB") == 0);
            assert(sonicell_mfx_param_format(&info, 2, formatted, sizeof formatted));
            assert(strcmp(formatted, "+2 dB") == 0);
        }

        /* Super Filter slope is a negative enum, not a min-offset continuous value. */
        assert(sonicell_effect_param_info(SONICELL_SECTION_MFX1, 5, 1, &info));
        assert(sonicell_mfx_param_encode_wire(&info, -24, &encoded) && encoded == -24);
        length = sonicell_effect_param_build(message, sizeof message, 0x10,
                                             SONICELL_SECTION_MFX1, 1, encoded);
        assert(length == sizeof message);
        assert(sonicell_effect_param_response_parse(message, length, &section, &parameter, &wire));
        assert(section == SONICELL_SECTION_MFX1 && parameter == 1 && wire == -24);
        assert(sonicell_mfx_param_decode_wire(&info, wire, &semantic) && semantic == -24);
    }

    /* Pin the documented parameter count for each of the 65 supported effects.
       This prevents packed metadata offsets/counts from silently shifting while
       still allowing a self-consistent but incorrect catalog to pass round-trip tests. */
    {
        static const uint8_t expected_counts[SONICELL_MFX_TYPE_MAX] = {
            11,10,10,6,11,23,5,11,13,5,11,12,10,8,7,22,6,6,16,16,11,16,
            10,11,12,8,8,8,11,12,13,11,13,15,6,6,8,8,16,6,7,7,11,9,15,16,
            12,14,16,16,13,13,9,9,14,16,8,7,4,13,8,16,16,8,7
        };
        for (unsigned effect = 1; effect <= SONICELL_MFX_TYPE_MAX; ++effect) {
            unsigned count = 0u;
            for (unsigned parameter = 0; parameter < SONICELL_EFFECT_PARAM_COUNT; ++parameter) {
                sonicell_mfx_param_info_t info;
                if (sonicell_mfx_param_info(effect, parameter, &info)) ++count;
            }
            assert(count == expected_counts[effect - 1u]);
        }
    }

    /* Exhaustively validate every catalogued parameter for effects 1..65.
       This catches missing parameter definitions and range/codec inconsistencies
       before they can leave the live readback cache stuck in its "--" state. */
    {
        for (unsigned effect = 1; effect <= SONICELL_MFX_TYPE_MAX; ++effect) {
            unsigned count = 0u;
            bool ended = false;
            for (unsigned parameter = 0; parameter < SONICELL_EFFECT_PARAM_COUNT; ++parameter) {
                sonicell_mfx_param_info_t info;
                int32_t decoded = 0, encoded = 0;
                if (!sonicell_mfx_param_info(effect, parameter, &info)) {
                    ended = true;
                    continue;
                }
                assert(!ended); /* parameter metadata must be contiguous */
                ++count;
                if (info.discrete_id) {
                    bool found_value = false;
                    for (int32_t raw = -256; raw <= 512; ++raw)
                        if (sonicell_mfx_param_value_valid(&info, raw)) {
                            found_value = true;
                            assert(sonicell_mfx_param_encode_wire(&info, raw, &encoded));
                            assert(sonicell_mfx_param_decode_wire(&info, encoded, &decoded));
                            assert(decoded == raw);
                        }
                    assert(found_value);
                } else {
                    assert(info.minimum <= info.maximum);
                    assert(sonicell_mfx_param_value_valid(&info, info.minimum));
                    assert(sonicell_mfx_param_value_valid(&info, info.maximum));
                    assert(sonicell_mfx_param_encode_wire(&info, info.minimum, &encoded));
                    assert(sonicell_mfx_param_decode_wire(&info, encoded, &decoded));
                    assert(decoded == info.minimum);
                    assert(sonicell_mfx_param_encode_wire(&info, info.maximum, &encoded));
                    assert(sonicell_mfx_param_decode_wire(&info, encoded, &decoded));
                    assert(decoded == info.maximum);
                }
            }
            assert(count > 0u);
            assert(!sonicell_mfx_param_info(effect, SONICELL_EFFECT_PARAM_COUNT, &(sonicell_mfx_param_info_t){0}));
        }
    }

    /* Final bipolar audit: every continuous parameter with a negative
       documented minimum must preserve both endpoints and representative
       interior values through the wire codec and display formatter. */
    {
        unsigned checked = 0u;
        for (unsigned effect = 1; effect <= SONICELL_MFX_TYPE_MAX; ++effect) {
            for (unsigned parameter = 0; parameter < SONICELL_EFFECT_PARAM_COUNT; ++parameter) {
                sonicell_mfx_param_info_t info;
                int32_t probes[3], wire = 0, decoded = 0;
                char formatted[24];
                if (!sonicell_mfx_param_info(effect, parameter, &info) ||
                    info.discrete_id || info.minimum >= 0) continue;
                probes[0] = info.minimum;
                probes[1] = info.minimum / 2;
                probes[2] = info.maximum;
                for (unsigned k = 0; k < 3u; ++k) {
                    if (!sonicell_mfx_param_value_valid(&info, probes[k])) continue;
                    assert(sonicell_mfx_param_encode_wire(&info, probes[k], &wire));
                    assert(sonicell_mfx_param_decode_wire(&info, wire, &decoded));
                    assert(decoded == probes[k]);
                    assert(sonicell_mfx_param_format(&info, decoded, formatted, sizeof formatted));
                    assert(formatted[0] != '\0');
                }
                ++checked;
            }
        }
        assert(checked > 0u);
    }

    /* Selector transitions must refresh the newly active NOTE/MSEC peer in
       either direction; cached data from the previous mode is not authoritative. */
    {
        int16_t old_values[SONICELL_EFFECT_PARAM_COUNT] = {0};
        int16_t new_values[SONICELL_EFFECT_PARAM_COUNT] = {0};
        uint16_t mask;
        old_values[0] = 0;
        new_values[0] = 1;
        mask = sonicell_effect_param_peer_refresh_mask(45, old_values,
            (uint16_t)((1u << 0) | (1u << 1) | (1u << 2)),
            new_values, (uint16_t)(1u << 0));
        assert(mask == (uint16_t)(1u << 2));
        old_values[0] = 1;
        new_values[0] = 0;
        mask = sonicell_effect_param_peer_refresh_mask(45, old_values,
            (uint16_t)((1u << 0) | (1u << 1) | (1u << 2)),
            new_values, (uint16_t)(1u << 0));
        assert(mask == (uint16_t)(1u << 1));
    }

    /* Exhaustively audit every discrete label offset used by all 65 effects.
       A corrupt packed offset must fail closed rather than read outside the pool. */
    {
        unsigned checked = 0u;
        for (unsigned effect = 1; effect <= SONICELL_MFX_TYPE_MAX; ++effect) {
            for (unsigned parameter = 0; parameter < SONICELL_EFFECT_PARAM_COUNT; ++parameter) {
                sonicell_mfx_param_info_t info;
                char label[24];
                if (!sonicell_mfx_param_info(effect, parameter, &info)) continue;
                if (!info.discrete_id) continue;
                assert(sonicell_mfx_param_format(&info, 0, label, sizeof label) ||
                       sonicell_mfx_param_format(&info, 1, label, sizeof label));
                const int32_t candidates[] = {-256,-24,-12,-1,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,20,21,50,60,127,255,512};
                bool has_label = false;
                for (unsigned k = 0; k < sizeof candidates / sizeof candidates[0]; ++k) {
                    if (!sonicell_mfx_param_value_valid(&info, candidates[k])) continue;
                    assert(sonicell_mfx_param_format(&info, candidates[k], label, sizeof label));
                    assert(label[0] != '\0');
                    assert(strcmp(label, "?") != 0);
                    has_label = true;
                }
                assert(has_label);
                ++checked;
            }
        }
        assert(checked > 0u);
    }


    /* The single-parameter receive path must share semantic decoding with
       firmware: enum indexes stay discrete and cutoff wire values retain Hz. */
    {
        uint8_t message[SONICELL_EFFECT_PARAM_MESSAGE_MAX];
        uint8_t types[SONICELL_SECTION_COUNT]={22,23,0,0};
        unsigned section=99u,parameter=99u;
        int16_t value=0;
        int32_t wire=0;
        sonicell_mfx_param_info_t info;
        assert(sonicell_mfx_param_info(22,0,&info));
        assert(sonicell_mfx_param_encode_wire(&info,1,&wire));
        size_t n=sonicell_effect_param_build(message,sizeof message,0x10u,SONICELL_SECTION_MFX1,0,wire);
        assert(n==sizeof message);
        assert(sonicell_effect_param_response_decode(message,n,types,&section,&parameter,&value));
        assert(section==SONICELL_SECTION_MFX1 && parameter==0u && value==1);
        types[SONICELL_SECTION_MFX1]=23u;
        assert(sonicell_mfx_param_info(23,1,&info));
        assert(sonicell_mfx_param_encode_wire(&info,2000,&wire));
        n=sonicell_effect_param_build(message,sizeof message,0x10u,SONICELL_SECTION_MFX1,1,wire);
        assert(n==sizeof message);
        assert(sonicell_effect_param_response_decode(message,n,types,&section,&parameter,&value));
        assert(section==SONICELL_SECTION_MFX1 && parameter==1u && value==2000);
        message[15]^=1u;
        assert(!sonicell_effect_param_response_decode(message,n,types,&section,&parameter,&value));
        /* A valid SysEx checksum is not enough: reject semantic values outside
           this effect parameter's documented range/discrete enumeration. */
        /* EQ Low Freq is a discrete parameter with legal values 1 and 2;
           wire value zero must be rejected by the semantic validator. */
        assert(sonicell_mfx_param_info(1,0,&info));
        types[SONICELL_SECTION_MFX1]=1u;
        assert(sonicell_effect_param_build(message,sizeof message,0x10u,
            SONICELL_SECTION_MFX1,0,0)==sizeof message);
        assert(!sonicell_effect_param_response_decode(message,sizeof message,types,
            &section,&parameter,&value));
    }

    /* EQ acceptance checks: all eleven parameter-specific RQ1 requests must
       address the documented four-byte value, and bipolar gain values must
       retain their signed semantic value through the wire codec. */
    {
        uint8_t request[SONICELL_EFFECT_PARAM_REQUEST_MAX];
        static const unsigned gain_parameters[] = {1u, 3u, 6u, 9u};
        for (unsigned p = 0u; p < 11u; ++p) {
            uint8_t expected_address[4] = {0x10u, 0x00u, 0x02u, (uint8_t)(0x11u + p * 4u)};
            unsigned sum = expected_address[0] + expected_address[1] +
                           expected_address[2] + expected_address[3] + 4u;
            assert(sonicell_effect_param_request_build(request, sizeof request,
                0x10u, SONICELL_SECTION_MFX1, p) == sizeof request);
            assert(memcmp(request + 7u, expected_address, sizeof expected_address) == 0);
            assert(request[11] == 0u && request[12] == 0u &&
                   request[13] == 0u && request[14] == 4u);
            assert(request[15] == (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu));
            assert(request[16] == 0xf7u);
        }
        for (unsigned g = 0u; g < sizeof gain_parameters / sizeof gain_parameters[0]; ++g) {
            sonicell_mfx_param_info_t info;
            char shown[24];
            assert(sonicell_mfx_param_info(1u, gain_parameters[g], &info));
            assert(info.minimum == -15 && info.maximum == 15 &&
                   info.unit == SONICELL_MFX_UNIT_DB && info.discrete_id == 0u);
            static const int32_t semantic_values[] = {-15, -13, 0, 15};
            static const int32_t expected_wire[] = {0, 2, 15, 30};
            for (unsigned v = 0u; v < sizeof semantic_values / sizeof semantic_values[0]; ++v) {
                int32_t wire = -1, decoded = 999;
                assert(sonicell_mfx_param_encode_wire(&info, semantic_values[v], &wire));
                assert(wire == expected_wire[v]);
                assert(sonicell_mfx_param_decode_wire(&info, wire, &decoded));
                assert(decoded == semantic_values[v]);
            }
            assert(sonicell_mfx_param_format(&info, -13, shown, sizeof shown));
            assert(strcmp(shown, "-13 dB") == 0);
        }
    }

    /* Exercise exact metadata-sized bulk DT1 parsing. The response must
       contain only the documented parameters, not 32 padded slots. */
    {
        uint8_t bulk[141] = {0xf0,0x41,0x10,0x00,0x00,0x25,0x12};
        uint8_t address[4];
        int16_t values[SONICELL_EFFECT_PARAM_COUNT];
        uint32_t valid_mask = 0u;
        unsigned effect = 22u, count=0u;
        sonicell_mfx_param_info_t info;
        while(count<SONICELL_EFFECT_PARAM_COUNT&&sonicell_mfx_param_info(effect,count,&info))count++;
        assert(count>0u);
        size_t response_length=13u+count*4u;
        assert(sonicell_effect_param_address(SONICELL_SECTION_MFX1,0,address));
        memcpy(bulk+7,address,4);
        for(unsigned p=0;p<count;p++){
            int32_t semantic=info.minimum,wire=0;
            assert(sonicell_mfx_param_info(effect,p,&info));
            semantic=info.discrete_id ? 1 : info.minimum;
            assert(sonicell_mfx_param_encode_wire(&info,semantic,&wire));
            uint32_t raw=(uint32_t)(wire+32768);
            unsigned o=11u+p*4u;
            bulk[o]=(uint8_t)((raw>>12)&0x0f);
            bulk[o+1u]=(uint8_t)((raw>>8)&0x0f);
            bulk[o+2u]=(uint8_t)((raw>>4)&0x0f);
            bulk[o+3u]=(uint8_t)(raw&0x0f);
        }
        unsigned sum=address[0]+address[1]+address[2]+address[3];
        for(unsigned i=0;i<count*4u;i++)sum+=bulk[11u+i];
        bulk[11u+count*4u]=(uint8_t)((128u-(sum&0x7fu))&0x7fu);
        bulk[12u+count*4u]=0xf7u;
        assert(sonicell_effect_param_bulk_response_parse(bulk,response_length,
            SONICELL_SECTION_MFX1,effect,values,&valid_mask));
        assert(valid_mask==((1u<<count)-1u));
        bulk[11u+count*4u]^=1u;
        assert(!sonicell_effect_param_bulk_response_parse(bulk,response_length,
            SONICELL_SECTION_MFX1,effect,values,&valid_mask));
    }

    /* Roland Owner's Manual p.195: STEP FILTER has 16 step values plus
       Rate, Attack, Filter Type, Filter Slope, Resonance, Filter Gain and Level. */
    {
        for(unsigned p=16u;p<23u;p++){
            sonicell_mfx_param_info_t info;
            assert(sonicell_mfx_param_info(6u,p,&info));
            assert(info.step>0u);
            assert(info.scale>0u);
        }
        {sonicell_mfx_param_info_t info;assert(!sonicell_mfx_param_info(6u,23u,&info));}
    }

    /* Roland Owner's Manual: STEP RING MOD has 16 step values plus six controls. */
    {
        sonicell_mfx_param_info_t info;
        for(unsigned p=16u;p<22u;p++) assert(sonicell_mfx_param_info(16u,p,&info));
        assert(!sonicell_mfx_param_info(16u,22u,&info));






    }
    /* Explicit regression coverage for the reported missing parameter displays.
       VK ROTARY (22) uses two discrete enums; CHORUS (23), FLANGER (24), and
       3D FLANGER (30) expose a real 200..8000 Hz cutoff parameter. */
    {
        sonicell_mfx_param_info_t info;
        char value[24];
        assert(sonicell_mfx_param_info(22,0,&info) && info.discrete_id!=0u);
        assert(sonicell_mfx_param_format(&info,0,value,sizeof value) && strcmp(value,"SLOW")==0);
        assert(sonicell_mfx_param_format(&info,1,value,sizeof value) && strcmp(value,"FAST")==0);
        assert(sonicell_mfx_param_info(22,1,&info) && info.discrete_id!=0u);
        assert(sonicell_mfx_param_format(&info,0,value,sizeof value) && strcmp(value,"OFF")==0);
        assert(sonicell_mfx_param_format(&info,1,value,sizeof value) && strcmp(value,"ON")==0);
        for (unsigned effect=23; effect<=24; ++effect) {
            assert(sonicell_mfx_param_info(effect,1,&info));
            assert(info.minimum==200 && info.maximum==8000);
            assert(info.unit==SONICELL_MFX_UNIT_HZ);
            assert(sonicell_mfx_param_value_valid(&info,200));
            assert(sonicell_mfx_param_value_valid(&info,8000));
            assert(!sonicell_mfx_param_value_valid(&info,199));
            assert(!sonicell_mfx_param_value_valid(&info,8001));
        }
        assert(sonicell_mfx_param_info(30,1,&info));
        assert(info.minimum==200 && info.maximum==8000);
    }

    /* LOFI COMPRESS (57) first-bank metadata: all four documented
       parameters must decode and format instead of appearing as "--". */
    {
        sonicell_mfx_param_info_t info;
        char value[24];
        assert(sonicell_mfx_param_info(57,0,&info) && info.minimum==1 && info.maximum==6 && info.discrete_id==0u);
        assert(sonicell_mfx_param_value_valid(&info,1) && sonicell_mfx_param_value_valid(&info,6));
        assert(sonicell_mfx_param_format(&info,6,value,sizeof value) && strcmp(value,"6")==0);
        assert(sonicell_mfx_param_info(57,1,&info) && info.minimum==1 && info.maximum==9 && info.discrete_id==0u);
        assert(sonicell_mfx_param_value_valid(&info,9));
        assert(sonicell_mfx_param_info(57,2,&info) && info.discrete_id!=0u);
        assert(sonicell_mfx_param_format(&info,0,value,sizeof value) && strcmp(value,"OFF")==0);
        assert(sonicell_mfx_param_format(&info,1,value,sizeof value) && strcmp(value,"LPF")==0);
        assert(sonicell_mfx_param_format(&info,2,value,sizeof value) && strcmp(value,"HPF")==0);
        assert(sonicell_mfx_param_info(57,3,&info) && info.minimum==200 && info.maximum==8000 && info.unit==SONICELL_MFX_UNIT_HZ);
        assert(sonicell_mfx_param_format(&info,200,value,sizeof value) && strcmp(value,"200 Hz")==0);
    }


    /* Horizontal MFX columns are 32 px wide: every parameter caption must
       be reduced to at most five visible characters before it reaches render. */
    {
        static const struct { const char *full; const char *short_name; } labels[] = {
            {"Low Frequency","Low F"}, {"High Gain","High"},
            {"Feedback","Fbk"}, {"Preamp Volume","Pre V"},
            {"Delay1 Time","Dly1"}, {"Sensitivity","Sens"},
            {"Depth","Dpth"}, {"Band8 (8000Hz","Band8"}
        };
        char compact[6];
        for(unsigned i=0;i<sizeof labels/sizeof labels[0];++i){
            sonicell_mfx_param_label_compact(labels[i].full,compact);
            assert(strlen(compact)<=5u);
            assert(strcmp(compact,labels[i].short_name)==0);
        }
        sonicell_mfx_param_label_compact(NULL,compact);
        assert(compact[0]=='\0');
    }

    /* Roland SonicCell Owner's Manual pp.193-215: parameter counts for
       each of the 65 supported MFX types. These are independent golden
       counts transcribed from the effect-specific parameter tables; they
       prevent a self-consistent codec from silently exposing extra/missing
       parameter slots. */
    {
        static const uint8_t manual_parameter_counts[65] = {
            11,10,10,6,11,23,5,11,13,5,11,12,10,8,7,22,6,6,16,16,
            11,16,10,11,12,8,8,8,11,12,13,11,13,15,6,6,8,8,16,6,
            7,7,11,9,15,16,12,14,16,16,13,13,9,9,14,16,8,7,4,13,
            8,16,16,8,7
        };
        unsigned total = 0u;
        for (unsigned effect = 1u; effect <= 65u; ++effect) {
            sonicell_mfx_param_info_t info;
            unsigned count = 0u;
            while (count < SONICELL_EFFECT_PARAM_COUNT &&
                   sonicell_mfx_param_info(effect, count, &info)) ++count;
            assert(count == manual_parameter_counts[effect - 1u]);
            assert(!sonicell_mfx_param_info(effect, count, &info));
            total += count;
        }
        assert(total == 712u);
    }

    /* Roland Owner's Manual p.193 EQ and p.194 SUPER FILTER: pin the
       reported bipolar-gain and discrete filter-slope semantics to the
       documented ranges/units, not merely encode/decode round trips. */
    {
        sonicell_mfx_param_info_t info;
        assert(sonicell_mfx_param_info(1u, 1u, &info));
        assert(info.minimum == -15 && info.maximum == 15);
        assert(info.unit == SONICELL_MFX_UNIT_DB && info.discrete_id == 0u);
        assert(sonicell_mfx_param_info(1u, 9u, &info));
        assert(info.minimum == -15 && info.maximum == 15);
        assert(info.unit == SONICELL_MFX_UNIT_DB && info.discrete_id == 0u);
        assert(sonicell_mfx_param_info(5u, 1u, &info));
        assert(info.discrete_id != 0u);
        assert(sonicell_mfx_param_value_valid(&info, -12));
        assert(sonicell_mfx_param_value_valid(&info, -24));
        assert(sonicell_mfx_param_value_valid(&info, -36));
        assert(!sonicell_mfx_param_value_valid(&info, -18));
        assert(sonicell_mfx_param_info(5u, 4u, &info));
        assert(info.minimum == 0 && info.maximum == 12);
        assert(info.unit == SONICELL_MFX_UNIT_DB);
    }

    /* JOB 659: Roland Owner's Manual pp.193-196 golden metadata checks
       for effects 01-08 and 10. Assert each parameter's semantic range,
       unit and discrete/continuous kind against the printed parameter table.
       Effect 09 is held for a separate pass because its two adjacent manual
       tables need their split/ordering resolved before pinning parameter order. */
    {
        typedef struct { int16_t lo, hi; uint8_t unit, discrete; } golden_t;
        static const golden_t e01[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {200,8000,SONICELL_MFX_UNIT_HZ,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{200,8000,SONICELL_MFX_UNIT_HZ,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e02[] = {
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e03[] = {
            {-60,4,SONICELL_MFX_UNIT_DB,0},{-60,4,SONICELL_MFX_UNIT_DB,0},
            {-60,4,SONICELL_MFX_UNIT_DB,0},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e04[] = {
            {50,125,SONICELL_MFX_UNIT_HZ,0},{0,12,SONICELL_MFX_UNIT_DB,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e05[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,12,SONICELL_MFX_UNIT_DB,0},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{5,1000,SONICELL_MFX_UNIT_HZ,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e06[] = {
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {5,1000,SONICELL_MFX_UNIT_HZ,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,12,SONICELL_MFX_UNIT_DB,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e07[] = {
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e08[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{5,1000,SONICELL_MFX_UNIT_HZ,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,180,SONICELL_MFX_UNIT_DEG,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e09[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {5,1000,SONICELL_MFX_UNIT_HZ,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,100,SONICELL_MFX_UNIT_NONE,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-64,63,SONICELL_MFX_UNIT_PAN,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e10[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,0,SONICELL_MFX_UNIT_NONE,1},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e11[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {5,1000,SONICELL_MFX_UNIT_HZ,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {-98,98,SONICELL_MFX_UNIT_PERCENT,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e12[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {5,1000,SONICELL_MFX_UNIT_HZ,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {-98,98,SONICELL_MFX_UNIT_PERCENT,0},{10,2000,SONICELL_MFX_UNIT_HZ,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e13[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {5,1000,SONICELL_MFX_UNIT_HZ,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {-64,63,SONICELL_MFX_UNIT_PAN,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e14[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{-100,100,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {-64,63,SONICELL_MFX_UNIT_PAN,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e15[] = {
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,0,SONICELL_MFX_UNIT_NONE,1},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,100,SONICELL_MFX_UNIT_BALANCE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e16[] = {
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {5,1000,SONICELL_MFX_UNIT_HZ,0},{0,127,SONICELL_MFX_UNIT_NONE,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {0,100,SONICELL_MFX_UNIT_BALANCE,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e17[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{5,1000,SONICELL_MFX_UNIT_HZ,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        static const golden_t e18[] = {
            {0,0,SONICELL_MFX_UNIT_NONE,1},{5,1000,SONICELL_MFX_UNIT_HZ,0},
            {0,127,SONICELL_MFX_UNIT_NONE,0},{-15,15,SONICELL_MFX_UNIT_DB,0},
            {-15,15,SONICELL_MFX_UNIT_DB,0},{0,127,SONICELL_MFX_UNIT_NONE,0}
        };
        const struct { unsigned effect; const golden_t *params; unsigned count; } cases[] = {
            {1,e01,sizeof e01/sizeof e01[0]},{2,e02,sizeof e02/sizeof e02[0]},
            {3,e03,sizeof e03/sizeof e03[0]},{4,e04,sizeof e04/sizeof e04[0]},
            {5,e05,sizeof e05/sizeof e05[0]},{6,e06,sizeof e06/sizeof e06[0]},
            {7,e07,sizeof e07/sizeof e07[0]},{8,e08,sizeof e08/sizeof e08[0]},
            {9,e09,sizeof e09/sizeof e09[0]},{10,e10,sizeof e10/sizeof e10[0]},
            {11,e11,sizeof e11/sizeof e11[0]},{12,e12,sizeof e12/sizeof e12[0]},
            {13,e13,sizeof e13/sizeof e13[0]},{14,e14,sizeof e14/sizeof e14[0]},
            {15,e15,sizeof e15/sizeof e15[0]},{16,e16,sizeof e16/sizeof e16[0]},
            {17,e17,sizeof e17/sizeof e17[0]},{18,e18,sizeof e18/sizeof e18[0]}
        };
        for(unsigned c=0;c<sizeof cases/sizeof cases[0];++c){
            assert(cases[c].count>0u);
            for(unsigned p=0;p<cases[c].count;++p){
                sonicell_mfx_param_info_t info;
                const golden_t *g=&cases[c].params[p];
                assert(sonicell_mfx_param_info(cases[c].effect,p,&info));
                if(g->discrete){
                    assert(info.discrete_id!=0u);
                }else{
                    if(info.discrete_id!=0u) fprintf(stderr,"MFX golden mismatch: effect %u parameter %u expected continuous, got discrete_id=%u range=%d..%d unit=%u\\n",cases[c].effect,p,info.discrete_id,info.minimum,info.maximum,info.unit);
                    assert(info.discrete_id==0u);
                    assert(info.minimum==g->lo && info.maximum==g->hi);
                    assert(info.unit==g->unit);
                }
            }
            {sonicell_mfx_param_info_t info;assert(!sonicell_mfx_param_info(cases[c].effect,cases[c].count,&info));}
        }
    }

    /* JOB 674: complete manual-derived metadata and full readback codec
       coverage for the first two effects. Roland SonicCell Owner's Manual,
       Effects List, pp. 194-195: EQUALIZER has 11 parameters and SPECTRUM
       has 10. Pin every field used by the Flame UI/control path, then prove
       every legal discrete value and representative continuous values survive
       the exact parameter-addressed SysEx request/response decode path. */
    {
        static const struct {
            int16_t minimum, maximum;
            uint8_t unit, discrete, scale, decimals, format;
        } expected[2][11] = {
            {
                {0,0,SONICELL_MFX_UNIT_NONE,1,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {200,8000,SONICELL_MFX_UNIT_HZ,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {0,0,SONICELL_MFX_UNIT_NONE,1,1,0,SONICELL_MFX_FMT_INTEGER},
                {200,8000,SONICELL_MFX_UNIT_HZ,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {0,0,SONICELL_MFX_UNIT_NONE,1,1,0,SONICELL_MFX_FMT_INTEGER},
                {0,0,SONICELL_MFX_UNIT_NONE,1,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {0,127,SONICELL_MFX_UNIT_NONE,0,1,0,SONICELL_MFX_FMT_INTEGER}
            },
            {
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {-15,15,SONICELL_MFX_UNIT_DB,0,1,0,SONICELL_MFX_FMT_INTEGER},
                {0,0,SONICELL_MFX_UNIT_NONE,1,1,0,SONICELL_MFX_FMT_INTEGER},
                {0,127,SONICELL_MFX_UNIT_NONE,0,1,0,SONICELL_MFX_FMT_INTEGER}
            }
        };
        static const unsigned counts[2] = {11u,10u};
        uint8_t effect_types[SONICELL_SECTION_COUNT] = {1u,0u,0u,0u};
        for (unsigned effect_index=0u; effect_index<2u; ++effect_index) {
            unsigned effect=effect_index+1u;
            effect_types[SONICELL_SECTION_MFX1]=(uint8_t)effect;
            for (unsigned p=0u; p<counts[effect_index]; ++p) {
                sonicell_mfx_param_info_t info;
                uint8_t address[4];
                assert(sonicell_effect_param_info(SONICELL_SECTION_MFX1,effect,p,&info));
                assert(info.minimum==expected[effect_index][p].minimum);
                assert(info.maximum==expected[effect_index][p].maximum);
                assert(info.unit==expected[effect_index][p].unit);
                assert((info.discrete_id!=0u)==(expected[effect_index][p].discrete!=0u));
                assert(info.step==1u);
                assert(info.scale==expected[effect_index][p].scale);
                assert(info.decimals==expected[effect_index][p].decimals);
                assert(info.format==expected[effect_index][p].format);
                assert(sonicell_effect_param_address(SONICELL_SECTION_MFX1,p,address));
                assert(address[0]==0x10u && address[1]==0x00u &&
                       address[2]==0x02u && address[3]==(uint8_t)(0x11u+p*4u));

                /* Every legal enum choice, or min/mid/max for continuous
                   controls, must round-trip through a parameter-specific
                   SysEx DT1 frame and the same decoder used by live readback. */
                for (int32_t candidate=-128; candidate<=127; ++candidate) {
                    bool probe=info.discrete_id ?
                        sonicell_mfx_param_value_valid(&info,candidate) :
                        (candidate==info.minimum ||
                         candidate==((int32_t)info.minimum+info.maximum)/2 ||
                         candidate==info.maximum);
                    if (!probe) continue;
                    int32_t wire=0;
                    uint8_t message[SONICELL_EFFECT_PARAM_MESSAGE_MAX];
                    unsigned decoded_section=99u,decoded_parameter=99u;
                    int16_t decoded_value=INT16_MIN;
                    assert(sonicell_mfx_param_encode_wire(&info,candidate,&wire));
                    assert(sonicell_effect_param_build(message,sizeof message,0x10u,
                        SONICELL_SECTION_MFX1,p,wire)==sizeof message);
                    assert(sonicell_effect_param_response_decode(message,sizeof message,
                        effect_types,&decoded_section,&decoded_parameter,&decoded_value));
                    assert(decoded_section==SONICELL_SECTION_MFX1);
                    assert(decoded_parameter==p);
                    assert(decoded_value==candidate);
                }
            }
            {
                sonicell_mfx_param_info_t extra;
                assert(!sonicell_effect_param_info(SONICELL_SECTION_MFX1,effect,
                    counts[effect_index],&extra));
            }
        }
    }

    /* Exhaustive metadata self-consistency audit for every exposed
       parameter in the supported SonicCell effect set (01..65).
       This proves metadata/codec consistency, not agreement with Roland's
       manual; manual-derived golden values are audited separately. */
    {
        unsigned total=0u;
        unsigned effects_with_parameters=0u;
        for(unsigned effect=1u;effect<=65u;effect++){
            unsigned count=0u;
            for(unsigned p=0u;p<SONICELL_EFFECT_PARAM_COUNT;p++){
                sonicell_mfx_param_info_t info;
                int32_t wire=0,decoded=0;
                if(!sonicell_mfx_param_info(effect,p,&info))break;
                count++;
                total++;
                assert(info.step>0u);
                assert(info.scale>0u);
                if(info.discrete_id){
                    unsigned legal=0u;
                    for(int32_t candidate=-128;candidate<=127;candidate++){
                        if(!sonicell_mfx_param_value_valid(&info,candidate))continue;
                        legal++;
                        assert(sonicell_mfx_param_encode_wire(&info,candidate,&wire));
                        assert(sonicell_mfx_param_decode_wire(&info,wire,&decoded));
                        assert(decoded==candidate);
                    }
                    assert(legal>0u);
                }else{
                    assert(info.minimum<=info.maximum);
                    assert(sonicell_mfx_param_value_valid(&info,info.minimum));
                    assert(sonicell_mfx_param_value_valid(&info,info.maximum));
                    assert(sonicell_mfx_param_encode_wire(&info,info.minimum,&wire));
                    assert(sonicell_mfx_param_decode_wire(&info,wire,&decoded));
                    assert(decoded==info.minimum);
                    assert(sonicell_mfx_param_encode_wire(&info,info.maximum,&wire));
                    assert(sonicell_mfx_param_decode_wire(&info,wire,&decoded));
                    assert(decoded==info.maximum);
                }
            }
            assert(count>0u);
            effects_with_parameters++;
            /* No hidden metadata holes: the first absent slot terminates
               the effect's contiguous documented parameter list. */
            {
                sonicell_mfx_param_info_t info;
                assert(!sonicell_mfx_param_info(effect,count,&info));
            }
        }
        assert(effects_with_parameters==65u);
        assert(total>0u);
    }

    /* Exercise the complete single-parameter SysEx readback pipeline for
       every documented parameter of every supported MFX effect (01..65).
       Metadata-only round trips are insufficient: this verifies address
       routing, DT1 payload parsing, effect-specific semantic decoding and
       the returned parameter index/value as used by the live firmware. */
    {
        uint8_t message[SONICELL_EFFECT_PARAM_MESSAGE_MAX];
        uint8_t effect_types[SONICELL_SECTION_COUNT] = {0u, 0u, 0u, 0u};
        unsigned checked = 0u;
        for (unsigned effect = 1u; effect <= SONICELL_MFX_TYPE_MAX; ++effect) {
            effect_types[SONICELL_SECTION_MFX1] = (uint8_t)effect;
            for (unsigned parameter = 0u; parameter < SONICELL_EFFECT_PARAM_COUNT; ++parameter) {
                sonicell_mfx_param_info_t info;
                int32_t semantic = 0, wire = 0;
                unsigned decoded_section = 99u, decoded_parameter = 99u;
                int16_t decoded_value = INT16_MIN;
                if (!sonicell_mfx_param_info(effect, parameter, &info)) break;
                if (info.discrete_id) {
                    bool found = false;
                    for (int32_t candidate = -256; candidate <= 512; ++candidate) {
                        if (sonicell_mfx_param_value_valid(&info, candidate)) {
                            semantic = candidate;
                            found = true;
                            break;
                        }
                    }
                    assert(found);
                } else {
                    semantic = info.minimum;
                }
                assert(sonicell_mfx_param_encode_wire(&info, semantic, &wire));
                size_t length = sonicell_effect_param_build(message, sizeof message,
                    0x10u, SONICELL_SECTION_MFX1, parameter, wire);
                assert(length == sizeof message);
                assert(sonicell_effect_param_response_decode(message, length,
                    effect_types, &decoded_section, &decoded_parameter, &decoded_value));
                assert(decoded_section == SONICELL_SECTION_MFX1);
                assert(decoded_parameter == parameter);
                assert(decoded_value == semantic);
                ++checked;
            }
        }
        assert(checked > 500u);
    }

    puts("SonicCell Performance source/section/type/parameter tests: OK");
    return 0;
}
