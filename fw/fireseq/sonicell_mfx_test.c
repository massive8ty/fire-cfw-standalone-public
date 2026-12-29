#include "sonicell_mfx.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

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
    puts("SonicCell MFX effects 01-09 metadata/readback tests: OK");
    return 0;
}
