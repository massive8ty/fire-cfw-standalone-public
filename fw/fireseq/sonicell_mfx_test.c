#include "sonicell_mfx.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const uint8_t counts[20]={11,10,10,6,11,23,5,11,13,5,11,12,10,8,7,22,6,6,21,23};
    uint8_t message[SONICELL_EFFECT_PARAM_MESSAGE_MAX];
    uint8_t types[SONICELL_SECTION_COUNT]={0};
    unsigned total=0;

    /* The selector exposes effects 00-65. Legacy metadata coverage below remains
       limited to the first 20 entries until the metadata module is removed. */
    assert(SONICELL_MFX_TYPE_MAX==65u);
    uint8_t effect_sysex[SONICELL_EFFECT_TYPE_MESSAGE_MAX];
    assert(sonicell_effect_type_build(effect_sysex,sizeof effect_sysex,0x10u,
        SONICELL_SECTION_MFX1,65u)>0u);
    assert(sonicell_effect_type_build(effect_sysex,sizeof effect_sysex,0x10u,
        SONICELL_SECTION_MFX1,66u)==0u);
    for(unsigned effect=1;effect<=20u;effect++){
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
                for(int32_t v=-20000;v<=20000;v++)if(sonicell_mfx_param_value_valid(&info,v)){semantic=v;found=true;break;}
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
    assert(total==231u);
    /* Explicit checks for the recovered 10-20 parameter schemas. */
    {
        sonicell_mfx_param_info_t info;
        /* 10 Speaker Simulator: Speaker Type, Mic Setting, Mic Level,
           Direct Level, Level. */
        assert(sonicell_mfx_param_info(10u,0u,&info) && info.discrete_id!=0u);
        assert(sonicell_mfx_param_info(10u,1u,&info) && info.discrete_id!=0u);
        for(unsigned p=2u;p<5u;p++)
            assert(sonicell_mfx_param_info(10u,p,&info) && !info.discrete_id &&
                   info.minimum==0 && info.maximum==127);
        /* The restored effect-specific corrections must not be lost. */
        assert(sonicell_mfx_param_info(16u,16u,&info) &&
               info.unit==SONICELL_MFX_UNIT_HZ && info.minimum==5 && info.maximum==1000);
        assert(sonicell_mfx_param_info(16u,20u,&info) &&
               info.unit==SONICELL_MFX_UNIT_BALANCE && !info.discrete_id &&
               info.minimum==0 && info.maximum==100);
        /* STEP FILTER (06), final seven parameters must match the manual:
           Rate, Attack, Filter Type, Filter Slope, Resonance, Gain, Level. */
        assert(sonicell_mfx_param_info(6u,16u,&info) && info.unit==SONICELL_MFX_UNIT_HZ &&
               info.minimum==5 && info.maximum==1000 && info.scale==100 && info.decimals==2);
        assert(sonicell_mfx_param_info(6u,17u,&info) && !info.discrete_id &&
               info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(6u,18u,&info) && info.discrete_id!=0u &&
               info.unit==SONICELL_MFX_UNIT_NONE && info.minimum==0 && info.maximum==0);
        assert(sonicell_mfx_param_value_valid(&info,0) &&
               sonicell_mfx_param_value_valid(&info,3) &&
               !sonicell_mfx_param_value_valid(&info,4));
        assert(sonicell_mfx_param_info(6u,19u,&info) && info.discrete_id!=0u &&
               info.unit==SONICELL_MFX_UNIT_NONE && info.minimum==0 && info.maximum==0);
        assert(sonicell_mfx_param_value_valid(&info,-12) &&
               sonicell_mfx_param_value_valid(&info,-24) &&
               sonicell_mfx_param_value_valid(&info,-36) &&
               !sonicell_mfx_param_value_valid(&info,-48));
        assert(sonicell_mfx_param_info(6u,20u,&info) && !info.discrete_id &&
               info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(6u,21u,&info) && !info.discrete_id &&
               info.unit==SONICELL_MFX_UNIT_DB && info.minimum==0 && info.maximum==12);
        assert(sonicell_mfx_param_info(6u,22u,&info) && !info.discrete_id &&
               info.minimum==0 && info.maximum==127);

        /* STEP PAN (19) and SLICER (20) must expose their sequence-wide
           controls after the 16 per-step values, not truncate at step 16. */
        assert(sonicell_mfx_param_info(19u,16u,&info) && info.unit==SONICELL_MFX_UNIT_HZ &&
               info.minimum==5 && info.maximum==1000);
        assert(sonicell_mfx_param_info(19u,20u,&info) && !info.discrete_id &&
               info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(20u,16u,&info) && info.unit==SONICELL_MFX_UNIT_HZ &&
               info.minimum==5 && info.maximum==1000);
        assert(sonicell_mfx_param_info(20u,20u,&info) && info.discrete_id!=0u);
        assert(sonicell_mfx_param_info(20u,21u,&info) && !info.discrete_id &&
               info.minimum==0 && info.maximum==127);
        assert(sonicell_mfx_param_info(20u,22u,&info) && !info.discrete_id &&
               info.minimum==0 && info.maximum==127);

    }
    {
        sonicell_mfx_param_info_t info;
        assert(!sonicell_mfx_param_info(21u,0u,&info));
        assert(!sonicell_mfx_param_info(65u,0u,&info));
        /* Effect 11 has eleven parameters too; the restored 11-20
           metadata must therefore support the same complete bulk readback. */
        assert(sonicell_effect_param_bulk_request_build(message,sizeof message,0x10u,
            SONICELL_SECTION_MFX1,11u)==SONICELL_EFFECT_PARAM_BULK_REQUEST_MAX);
        assert(memcmp(message+7u,(uint8_t[]){0x10,0x00,0x02,0x11},4u)==0);
        assert(message[11]==0u && message[12]==0u &&
               message[13]==0u && message[14]==44u);
        assert(sonicell_effect_param_bulk_request_build(message,sizeof message,0x10u,
            SONICELL_SECTION_MFX1,1u)==SONICELL_EFFECT_PARAM_BULK_REQUEST_MAX);
        /* EQ 01 requests all eleven four-byte values in one 44-byte block,
           beginning at the first parameter address. RQ1 itself is 17 bytes. */
        assert(memcmp(message+7u,(uint8_t[]){0x10,0x00,0x02,0x11},4u)==0);
        assert(message[11]==0u && message[12]==0u &&
               message[13]==0u && message[14]==44u);
        assert(message[15]==0xf7u || message[16]==0xf7u);
    }
    /* Full EQ 01 bulk-response fixture: 11 parameters, 44 data bytes,
       57-byte DT1 frame, and atomic validity mask. The fixture is assembled
       independently of the request builder. */
    {
        uint8_t frame[57]={0xf0,0x41,0x10,0x00,0x00,0x25,0x12,
            0x10,0x00,0x02,0x11};
        static const int32_t wire_values[11]={1,2,15,22,3,8,11,3,0,2,100};
        static const int16_t expected_values[11]={2,-13,6300,7,40,1250,-4,40,1,-13,100};
        int16_t values[SONICELL_EFFECT_PARAM_COUNT];
        uint32_t valid_mask=0u;
        unsigned sum=0u;
        for(unsigned p=0;p<11u;p++){
            unsigned encoded=(unsigned)(wire_values[p]+32768);
            unsigned o=11u+p*4u;
            frame[o]=(uint8_t)((encoded>>12)&0x0fu);
            frame[o+1u]=(uint8_t)((encoded>>8)&0x0fu);
            frame[o+2u]=(uint8_t)((encoded>>4)&0x0fu);
            frame[o+3u]=(uint8_t)(encoded&0x0fu);
        }
        for(unsigned i=7u;i<55u;i++)sum+=frame[i];
        frame[55]=(uint8_t)((128u-(sum&0x7fu))&0x7fu);
        frame[56]=0xf7u;
        assert(sonicell_effect_param_bulk_response_parse(frame,sizeof frame,
            SONICELL_SECTION_MFX1,1u,values,&valid_mask));
        assert(valid_mask==0x7ffu);
        for(unsigned p=0;p<11u;p++)assert(values[p]==expected_values[p]);
        /* Reject truncated, wrong-address, and bad-checksum snapshots. */
        assert(!sonicell_effect_param_bulk_response_parse(frame,56u,
            SONICELL_SECTION_MFX1,1u,values,&valid_mask));
        frame[10]=0x12u;
        assert(!sonicell_effect_param_bulk_response_parse(frame,sizeof frame,
            SONICELL_SECTION_MFX1,1u,values,&valid_mask));
        frame[10]=0x11u; frame[55]^=1u;
        assert(!sonicell_effect_param_bulk_response_parse(frame,sizeof frame,
            SONICELL_SECTION_MFX1,1u,values,&valid_mask));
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
            assert(compact[0]!='\0' && compact[5]=='\0');
        }
        /* Both middle-band frequency controls use the same 17 discrete
           SonicCell choices, not a continuous 200-8000 Hz integer range. */
        for(unsigned p=2u;p<=5u;p+=3u){
            assert(sonicell_mfx_param_info(1u,p,&info));
            assert(info.discrete_id!=0u && info.unit==SONICELL_MFX_UNIT_NONE);
            assert(sonicell_mfx_param_value_valid(&info,6300));
            assert(sonicell_mfx_param_encode_wire(&info,6300,&wire) && wire==15);
            assert(sonicell_effect_param_build(message,sizeof message,0x10u,
                SONICELL_SECTION_MFX1,p,wire)==sizeof message);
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
        /* Hardware DT1 edits use zero-based indexes 0..2. */
        for(int32_t wire_index=0;wire_index<3;wire_index++){
            assert(sonicell_mfx_param_decode_wire(&info,wire_index,&semantic_decoded));
            assert(semantic_decoded==wire_index+1);
        }
        assert(!sonicell_mfx_param_decode_wire(&info,7,&semantic_decoded));
        assert(sonicell_mfx_param_info(1u,10u,&info));
        assert(info.minimum==0 && info.maximum==127);
    }
    /* Complete EQ 01 control contract: metadata, encoder increments,
       boundary clamping, formatting, and all eleven RQ1 parameter addresses. */
    {
        static const uint8_t expected_addresses[11][4]={
            {0x10,0x00,0x02,0x11},{0x10,0x00,0x02,0x15},
            {0x10,0x00,0x02,0x19},{0x10,0x00,0x02,0x1d},
            {0x10,0x00,0x02,0x21},{0x10,0x00,0x02,0x25},
            {0x10,0x00,0x02,0x29},{0x10,0x00,0x02,0x2d},
            {0x10,0x00,0x02,0x31},{0x10,0x00,0x02,0x35},
            {0x10,0x00,0x02,0x39}
        };
        static const unsigned gains[4]={1u,3u,6u,9u};
        static const int8_t q_values[5]={5,10,20,40,80};
        sonicell_mfx_param_info_t info;
        int32_t semantic_decoded;
        char shown[20];
        for(unsigned p=0;p<11u;p++){
            assert(sonicell_effect_param_request_build(message,sizeof message,0x10u,
                SONICELL_SECTION_MFX1,p)==SONICELL_EFFECT_PARAM_REQUEST_MAX);
            assert(memcmp(message+7u,expected_addresses[p],4u)==0);
            assert(sonicell_mfx_param_info(1u,p,&info));
            assert(info.step==1u && info.scale==1u);
        }
        for(unsigned g=0;g<4u;g++){
            assert(sonicell_mfx_param_info(1u,gains[g],&info));
            assert(sonicell_mfx_param_adjust(&info,-15,-1)==-15);
            assert(sonicell_mfx_param_adjust(&info,-15,1)==-14);
            assert(sonicell_mfx_param_adjust(&info,14,1)==15);
            assert(sonicell_mfx_param_adjust(&info,15,1)==15);
            assert(sonicell_mfx_param_adjust(&info,0,-1)==-1);
            assert(sonicell_mfx_param_format(&info,0,shown,sizeof shown));
            assert(strcmp(shown,"0 dB")==0);
            assert(sonicell_mfx_param_format(&info,15,shown,sizeof shown));
            assert(strcmp(shown,"+15 dB")==0);
        }
        for(unsigned p=4u;p<=7u;p+=3u){
            assert(sonicell_mfx_param_info(1u,p,&info));
            if(p==7u){
                /* M2Q uses the five zero-based choice indexes 0..4. */
                for(int32_t wire_index=0;wire_index<5;wire_index++){
                    assert(sonicell_mfx_param_decode_wire(&info,wire_index,&semantic_decoded));
                    assert(semantic_decoded==q_values[wire_index]);
                }
                assert(!sonicell_mfx_param_decode_wire(&info,10,&semantic_decoded));
            }
            for(unsigned q=0;q<5u;q++){
                assert(sonicell_mfx_param_value_valid(&info,q_values[q]));
                assert(sonicell_mfx_param_adjust(&info,q_values[q],1)==q_values[q<4u?q+1u:4u]);
                assert(sonicell_mfx_param_adjust(&info,q_values[q],-1)==q_values[q?q-1u:0u]);
            }
        }
        assert(sonicell_mfx_param_info(1u,0u,&info));
        assert(sonicell_mfx_param_adjust(&info,1,-1)==1);
        assert(sonicell_mfx_param_adjust(&info,1,1)==2);
        assert(sonicell_mfx_param_info(1u,8u,&info));
        assert(sonicell_mfx_param_adjust(&info,1,-1)==1);
        assert(sonicell_mfx_param_adjust(&info,1,1)==2);
        static const int16_t mid_freqs[17]={200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000};
        assert(sonicell_mfx_param_info(1u,2u,&info));
        for(unsigned i=0;i<17u;i++){
            assert(sonicell_mfx_param_value_valid(&info,mid_freqs[i]));
            assert(sonicell_mfx_param_adjust(&info,mid_freqs[i],1)==mid_freqs[i<16u?i+1u:16u]);
            assert(sonicell_mfx_param_adjust(&info,mid_freqs[i],-1)==mid_freqs[i?i-1u:0u]);
        }
        assert(sonicell_mfx_param_format(&info,6300,shown,sizeof shown));
        assert(strcmp(shown,"6.3 kHz")==0);
        assert(sonicell_mfx_param_info(1u,5u,&info));
        for(unsigned i=0;i<17u;i++){
            assert(sonicell_mfx_param_value_valid(&info,mid_freqs[i]));
            assert(sonicell_mfx_param_adjust(&info,mid_freqs[i],1)==mid_freqs[i<16u?i+1u:16u]);
            assert(sonicell_mfx_param_adjust(&info,mid_freqs[i],-1)==mid_freqs[i?i-1u:0u]);
        }
        assert(sonicell_mfx_param_info(1u,10u,&info));
        assert(sonicell_mfx_param_adjust(&info,0,-1)==0);
        assert(sonicell_mfx_param_adjust(&info,127,1)==127);
        assert(sonicell_mfx_param_format(&info,127,shown,sizeof shown));
        assert(strcmp(shown,"127")==0);
    }
    /* Independent SonicCell EQ DT1 response fixtures. These frames are assembled
       from the documented MFX1 parameter address sequence and raw nibble payload;
       deliberately do not call sonicell_effect_param_build(), so request/write
       address bugs cannot make this response test pass by round-trip symmetry. */
    {
        unsigned section=99u,parameter=99u;
        int16_t decoded=INT16_MIN;
        static const uint8_t eq_addresses[11][4]={
            {0x10,0x00,0x02,0x11},{0x10,0x00,0x02,0x15},
            {0x10,0x00,0x02,0x19},{0x10,0x00,0x02,0x1d},
            {0x10,0x00,0x02,0x21},{0x10,0x00,0x02,0x25},
            {0x10,0x00,0x02,0x29},{0x10,0x00,0x02,0x2d},
            {0x10,0x00,0x02,0x31},{0x10,0x00,0x02,0x35},
            {0x10,0x00,0x02,0x39}
        };
        static const int32_t semantic_values[11]={
            2,-13,6300,7,20,1250,-4,40,3,-13,100
        };
        static const int32_t wire_values[11]={
            1,2,15,22,2,8,11,3,2,2,100
        };
        for(unsigned p=0;p<11u;p++){
            uint8_t frame[17]={0xf0,0x41,0x10,0x00,0x00,0x25,0x12};
            unsigned sum=0u;
            unsigned encoded=(unsigned)(wire_values[p]+32768);
            memcpy(frame+7u,eq_addresses[p],4u);
            frame[11]=(uint8_t)((encoded>>12)&0x0fu);
            frame[12]=(uint8_t)((encoded>>8)&0x0fu);
            frame[13]=(uint8_t)((encoded>>4)&0x0fu);
            frame[14]=(uint8_t)(encoded&0x0fu);
            for(unsigned i=0;i<4u;i++)sum+=eq_addresses[p][i];
            for(unsigned i=0;i<4u;i++)sum+=frame[11u+i];
            frame[15]=(uint8_t)((128u-(sum&0x7fu))&0x7fu);
            frame[16]=0xf7u;
            if(!sonicell_effect_param_response_decode(frame,sizeof frame,
                types,&section,&parameter,&decoded)){
                fprintf(stderr,"EQ fixture decode failed p=%u wire=%ld address=%02x:%02x:%02x:%02x checksum=%02x\\n",
                    p,(long)wire_values[p],frame[7],frame[8],frame[9],frame[10],frame[15]);
                return 1;
            }
            assert(section==SONICELL_SECTION_MFX1 && parameter==p);
            assert(decoded==semantic_values[p]);
        }
        /* Reject an adjacent address and a checksum-corrupted response. */
        {
            uint8_t frame[17]={0xf0,0x41,0x10,0x00,0x00,0x25,0x12,
                0x10,0x00,0x02,0x12,0x08,0x00,0x00,0x02,0x00,0xf7};
            unsigned sum=0u;
            for(unsigned i=7u;i<15u;i++)sum+=frame[i];
            frame[15]=(uint8_t)((128u-(sum&0x7fu))&0x7fu);
            assert(!sonicell_effect_param_response_decode(frame,sizeof frame,
                types,&section,&parameter,&decoded));
            frame[7]=0x11u;
            frame[15]^=1u;
            assert(!sonicell_effect_param_response_decode(frame,sizeof frame,
                types,&section,&parameter,&decoded));
        }
    }
    /* Recovered historical STEP RING MOD corrections (effect 16):
       parameter 17 is Rate and parameter 21 is continuous Balance. */
    {
        sonicell_mfx_param_info_t info;
        assert(sonicell_mfx_param_info(16u,16u,&info));
        assert(info.unit==SONICELL_MFX_UNIT_HZ && info.minimum==5 && info.maximum==1000);
        assert(sonicell_mfx_param_info(16u,20u,&info));
        assert(info.discrete_id==0u && info.minimum==0 && info.maximum==100);
        assert(info.unit==SONICELL_MFX_UNIT_BALANCE);
    }
    /* Speaker Simulator (Owner's Manual p.196): 16 speaker types,
       three mic positions, then three 0..127 level controls. */
    {
        sonicell_mfx_param_info_t info;
        char shown[20];
        assert(sonicell_mfx_param_info(10u,0u,&info));
        assert(info.discrete_id!=0u);
        for(int32_t v=0;v<16;v++)assert(sonicell_mfx_param_value_valid(&info,v));
        assert(!sonicell_mfx_param_value_valid(&info,16));
        assert(sonicell_mfx_param_format(&info,0,shown,sizeof shown));
        assert(strcmp(shown,"SMALL 1")==0);
        assert(sonicell_mfx_param_info(10u,1u,&info));
        assert(info.discrete_id!=0u);
        /* Mic Setting is the one-based SonicCell enum 1, 2, 3;
           DT1 wire indexes are translated to these display values. */
        for(int32_t v=1;v<=3;v++)assert(sonicell_mfx_param_value_valid(&info,v));
        assert(!sonicell_mfx_param_value_valid(&info,0));
        assert(!sonicell_mfx_param_value_valid(&info,4));
        for(unsigned p=2u;p<5u;p++){
            assert(sonicell_mfx_param_info(10u,p,&info));
            assert(info.minimum==0 && info.maximum==127);
            assert(sonicell_mfx_param_value_valid(&info,0));
            assert(sonicell_mfx_param_value_valid(&info,127));
        }
    }
    /* Five-character mixed-case labels cover every distinct metadata name
       used by effects 01-20; parameter metadata and ordering remain untouched. */
    {
        static const struct { const char *source; const char *shown; } cases[] = {
            {"Low Freq","LoFrq"},{"Low Gain","LoGn"},
            {"Mid1 Freq","M1Frq"},{"Mid1 Gain","M1Gn"},{"Mid1 Q","M1Q"},
            {"Mid2 Freq","M2Frq"},{"Mid2 Gain","M2Gn"},{"Mid2 Q","M2Q"},
            {"High Freq","HiFrq"},{"High Gain","HiGn"},{"Level","Level"},
            {"Band1 (250Hz","250Hz"},{"Band2 (500Hz","500Hz"},
            {"Band3 (1000H","1kHz"},{"Band4 (1250H","1250"},
            {"Band5 (2000H","2kHz"},{"Band6 (3150H","3150"},
            {"Band7 (4000H","4kHz"},{"Band8 (8000H","8kHz"},
            {"Q","Q"},{"Boost/Cut Lo","BstLo"},{"Boost/Cut Mi","BstMd"},
            {"Boost/Cut Hi","BstHi"},{"Anti Phase L","AntPL"},
            {"Anti Phase M","AntPM"},{"Low Boost SW","LoBst"},
            {"Low Boost Le","LoLvl"},{"Boost Freq","BstFr"},
            {"Boost Gain","BstGn"},{"Boost Width","BstWd"},
            {"Filter Type","FilTp"},{"Filter Slope","FilSl"},
            {"Cutoff Freq","CutFr"},{"Res","Res"},{"F Gain","FGn"},
            {"Mod SW","ModSw"},{"Mod Wave","ModWv"},{"Rate","Rate"},
            {"Depth","Dpth"},{"Attack","Atk"},{"Manual","Man"},
            {"Sens","Sens"},{"Mix","Mix"},{"Peak","Peak"},
            {"Polarity","Pol"},{"Phase","Phas"},{"Drive SW","DrvSw"},
            {"Drive","Drive"},{"Vowel 1","Vwl1"},{"Vowel 2","Vwl2"},
            {"Input Sync","InSyn"},{"Input Thresh","InThr"},{"Pan","Pan"},
            {"Speaker","Spkr"},{"Mic Set","MicSt"},{"Mic Level","MicLv"},
            {"Direct Level","DirLv"},{"Mode","Mode"},{"X Fbk","XFbk"},
            {"Step Rate","StpRt"},{"Speed","Spd"},{"Freq","Frq"},{"Bal","Bal"}
        };
        char compact[6];
        for(unsigned i=0u;i<sizeof cases/sizeof cases[0];++i){
            sonicell_mfx_param_label_compact(cases[i].source,compact);
            assert(strcmp(compact,cases[i].shown)==0);
            assert(strlen(compact)<=5u);
        }
        for(unsigned step=1u;step<=16u;++step){
            char source[8],expected[6];
            source[0]='S';source[1]='T';source[2]='E';source[3]='P';source[4]=' ';
            source[5]=(char)('0'+step/10u);source[6]=(char)('0'+step%10u);source[7]='\0';
            expected[0]='S';expected[1]='t';expected[2]='p';
            expected[3]=source[5];expected[4]=source[6];expected[5]='\0';
            sonicell_mfx_param_label_compact(source,compact);
            assert(strcmp(compact,expected)==0);
        }
    }
    /* Full Performance MFX block lengths match the supplied SonicCell captures:
       17 common bytes + 10/11 four-byte parameters + 13-byte DT1 framing. */
    {
        static const uint8_t common[17]={2,127,0,0,0,0,64,0,64,0,64,0,64,0,0,0,0};
        int16_t values[SONICELL_EFFECT_PARAM_COUNT]={0};
        uint8_t full[17u+SONICELL_EFFECT_PARAM_COUNT*4u+13u];
        uint32_t mask=0u;
        for(unsigned p=0;p<11u;p++) {
            sonicell_mfx_param_info_t info;
            int32_t candidate=0;
            assert(sonicell_mfx_param_info(1u,p,&info));
            if(info.discrete_id){
                bool found=false;
                for(int32_t v=-20000;v<=20000;v++){
                    if(sonicell_mfx_param_value_valid(&info,v)){candidate=v;found=true;break;}
                }
                assert(found);
            }else candidate=info.minimum;
            assert(sonicell_mfx_param_value_valid(&info,candidate));
            values[p]=(int16_t)candidate;
            mask|=UINT32_C(1)<<p;
        }
        assert(sonicell_effect_performance_block_build(full,sizeof full,0x10u,
            SONICELL_SECTION_MFX1,1u,common,values,mask)==74u);
        assert(memcmp(full,(uint8_t[]){0xf0,0x41,0x10,0,0,0x25,0x12,0x10,0,2,0},11u)==0);
        assert(full[11]==1u);
        assert(sonicell_effect_performance_block_build(full,sizeof full,0x10u,
            SONICELL_SECTION_MFX1,2u,common,values,mask)==0u); /* incomplete mask for effect 02 */
        mask=0u;
        for(unsigned p=0;p<10u;p++){
            sonicell_mfx_param_info_t info;
            int32_t candidate=0;
            assert(sonicell_mfx_param_info(2u,p,&info));
            if(info.discrete_id){
                bool found=false;
                for(int32_t v=-20000;v<=20000;v++){
                    if(sonicell_mfx_param_value_valid(&info,v)){candidate=v;found=true;break;}
                }
                assert(found);
            }else candidate=info.minimum;
            assert(sonicell_mfx_param_value_valid(&info,candidate));
            values[p]=(int16_t)candidate;
            mask|=UINT32_C(1)<<p;
        }
        assert(sonicell_effect_performance_block_build(full,sizeof full,0x10u,
            SONICELL_SECTION_MFX1,2u,common,values,mask)==70u);
        assert(full[11]==2u);
    }
    puts("SonicCell MFX effects 01-20 metadata/readback tests: OK");
    return 0;
}
