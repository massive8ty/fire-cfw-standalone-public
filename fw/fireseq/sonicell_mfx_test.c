#include "sonicell_mfx.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const uint8_t counts[9]={11,10,10,6,11,23,5,11,13};
    uint8_t message[SONICELL_EFFECT_PARAM_MESSAGE_MAX];
    uint8_t types[SONICELL_SECTION_COUNT]={0};
    unsigned total=0;

    /* Only MFX effects 01-09 are currently enabled in firmware. */
    assert(SONICELL_MFX_TYPE_MAX==9u);
    for(unsigned effect=1;effect<=9u;effect++){
        types[SONICELL_SECTION_MFX1]=(uint8_t)effect;
        for(unsigned p=0;p<counts[effect-1u];p++){
            sonicell_mfx_param_info_t info;
            int32_t semantic,wire;
            unsigned section=99u,parameter=99u;
            int16_t decoded=INT16_MIN;
            assert(sonicell_mfx_param_info(effect,p,&info));
            assert(info.step>0u && info.scale>0u);
            if(info.discrete_id){
                bool found=false;
                for(int32_t v=-128;v<=127;v++)if(sonicell_mfx_param_value_valid(&info,v)){semantic=v;found=true;break;}
                assert(found);
            }else{
                assert(info.minimum<=info.maximum);
                semantic=info.minimum;
                assert(sonicell_mfx_param_value_valid(&info,semantic));
                assert(sonicell_mfx_param_value_valid(&info,info.maximum));
            }
            assert(sonicell_mfx_param_encode_wire(&info,semantic,&wire));
            assert(sonicell_effect_param_build(message,sizeof message,0x10u,
                SONICELL_SECTION_MFX1,p,wire)==sizeof message);
            assert(sonicell_effect_param_response_decode(message,sizeof message,
                types,&section,&parameter,&decoded));
            assert(section==SONICELL_SECTION_MFX1 && parameter==p && decoded==semantic);
            total++;
        }
        {
            sonicell_mfx_param_info_t extra;
            assert(!sonicell_mfx_param_info(effect,counts[effect-1u],&extra));
        }
    }
    assert(total==100u);
    {
        sonicell_mfx_param_info_t info;
        assert(!sonicell_mfx_param_info(10u,0u,&info));
        assert(!sonicell_mfx_param_info(65u,0u,&info));
        assert(!sonicell_effect_param_bulk_request_build(message,sizeof message,0x10u,
            SONICELL_SECTION_MFX1,10u));
        assert(sonicell_effect_param_bulk_request_build(message,sizeof message,0x10u,
            SONICELL_SECTION_MFX1,1u)==SONICELL_EFFECT_PARAM_BULK_REQUEST_MAX);
    }
    /* Roland SonicCell Owner's Manual, MFX 01 EQUALIZER (p. 192):
       Low Freq 200/400 Hz; four gains -15..+15 dB; two mid frequencies
       200..8000 Hz; Q 0.5/1/2/4/8; High Freq 2/4/8 kHz; Level 0..127. */
    {
        static const char *const labels[11]={
            "Low Freq","Low Gain","Mid1 Freq","Mid1 Gain","Mid1 Q",
            "Mid2 Freq","Mid2 Gain","Mid2 Q","High Freq","High Gain","Level"
        };
        sonicell_mfx_param_info_t info;
        char shown[20], compact[6];
        int32_t wire=0, semantic_decoded=0;
        unsigned section=99u,parameter=99u;
        int16_t decoded=INT16_MIN;
        types[SONICELL_SECTION_MFX1]=1u;

        assert(sonicell_mfx_param_info(1u,0u,&info) && info.discrete_id!=0u);
        assert(sonicell_mfx_param_value_valid(&info,1));
        assert(sonicell_mfx_param_value_valid(&info,2));
        assert(!sonicell_mfx_param_value_valid(&info,0));
        assert(sonicell_mfx_param_format(&info,2,shown,sizeof shown));
        assert(strcmp(shown,"400 Hz")==0);

        for(unsigned p=0;p<11u;p++){
            assert(sonicell_mfx_param_info(1u,p,&info));
            sonicell_mfx_param_label_compact(labels[p],compact);
            assert(compact[0]!='\\0' && compact[5]=='\\0');
        }
        /* Both middle-band frequency controls must accept a live 6300 Hz
           readback and preserve it through the DT1 response decoder. */
        for(unsigned p=2u;p<=5u;p+=3u){
            assert(sonicell_mfx_param_info(1u,p,&info));
            assert(info.minimum==200 && info.maximum==8000 &&
                   info.unit==SONICELL_MFX_UNIT_HZ && info.scale==1u);
            assert(sonicell_mfx_param_value_valid(&info,6300));
            assert(sonicell_effect_param_build(message,sizeof message,0x10u,
                SONICELL_SECTION_MFX1,p,6300)==sizeof message);
            assert(sonicell_effect_param_response_decode(message,sizeof message,
                types,&section,&parameter,&decoded));
            assert(section==SONICELL_SECTION_MFX1 && parameter==p && decoded==6300);
        }
        /* All four EQ gains are bipolar dB controls. In particular, Roland
           wire value 2 must decode to -13 dB, not +2 dB. */
        static const unsigned gain_parameters[4]={1u,3u,6u,9u};
        for(unsigned g=0;g<4u;g++){
            unsigned p=gain_parameters[g];
            assert(sonicell_mfx_param_info(1u,p,&info));
            assert(info.minimum==-15 && info.maximum==15 &&
                   info.unit==SONICELL_MFX_UNIT_DB);
            assert(sonicell_mfx_param_encode_wire(&info,-13,&wire) && wire==2);
            assert(sonicell_mfx_param_decode_wire(&info,wire,&semantic_decoded));
            assert(semantic_decoded==-13);
            assert(sonicell_mfx_param_format(&info,semantic_decoded,shown,sizeof shown));
            assert(strcmp(shown,"-13 dB")==0);
        }
        assert(sonicell_mfx_param_info(1u,8u,&info) && info.discrete_id!=0u);
        assert(sonicell_mfx_param_value_valid(&info,1));
        assert(sonicell_mfx_param_value_valid(&info,2));
        assert(sonicell_mfx_param_value_valid(&info,3));
        assert(sonicell_mfx_param_info(1u,10u,&info));
        assert(info.minimum==0 && info.maximum==127);
    }
    puts("SonicCell MFX effects 01-09 metadata/readback tests: OK");
    return 0;
}
