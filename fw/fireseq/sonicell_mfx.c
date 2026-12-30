#include "sonicell_mfx.h"
#include "roland_sysex.h"
#include <string.h>

bool sonicell_section_select(uint8_t *selected, unsigned side_button)
{
    if (!selected || side_button >= SONICELL_SECTION_COUNT) return false;
    *selected = (uint8_t)side_button;
    return true;
}

sonicell_section_t sonicell_section_get(uint8_t selected)
{
    return selected < SONICELL_SECTION_COUNT ? (sonicell_section_t)selected : SONICELL_SECTION_MFX1;
}



uint8_t sonicell_effect_type_get(const uint8_t types[SONICELL_SECTION_COUNT], unsigned section)
{
    if (!types || section >= SONICELL_SECTION_COUNT) return 0u;
    if (types[section] > (section == SONICELL_SECTION_CHORUS ? SONICELL_CHORUS_TYPE_MAX : SONICELL_MFX_TYPE_MAX)) return 0u;
    return types[section];
}

size_t sonicell_effect_type_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, uint8_t type)
{
    static const uint8_t addresses[SONICELL_SECTION_COUNT][4] = {
        {0x10, 0x00, 0x02, 0x00}, {0x10, 0x00, 0x08, 0x00},
        {0x10, 0x00, 0x0a, 0x00}, {0x10, 0x00, 0x04, 0x00}
    };
    uint8_t max_type;
    if (section >= SONICELL_SECTION_COUNT) return 0u;
    max_type = section == SONICELL_SECTION_CHORUS ? SONICELL_CHORUS_TYPE_MAX : SONICELL_MFX_TYPE_MAX;
    if (type > max_type) return 0u;
    return sonicell_dt1_build(out, capacity, device_id, addresses[section], &type, 1u);
}


size_t sonicell_effect_type_request_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section)
{
    static const uint8_t addresses[SONICELL_SECTION_COUNT][4] = {
        {0x10,0x00,0x02,0x00},{0x10,0x00,0x08,0x00},
        {0x10,0x00,0x0a,0x00},{0x10,0x00,0x04,0x00}
    };
    static const uint8_t size[4]={0,0,0,1};
    if(section>=SONICELL_SECTION_COUNT)return 0u;
    return sonicell_rq1_build(out,capacity,device_id,addresses[section],size);
}

bool sonicell_effect_type_response_parse(const uint8_t *message,size_t length,unsigned *section,uint8_t *type)
{
    static const uint8_t addresses[SONICELL_SECTION_COUNT][4] = {
        {0x10,0x00,0x02,0x00},{0x10,0x00,0x08,0x00},
        {0x10,0x00,0x0a,0x00},{0x10,0x00,0x04,0x00}
    };
    if(!message || !section || !type || length!=14u || message[0]!=0xf0 ||
       message[1]!=0x41 || message[5]!=0x25 || message[6]!=0x12 || message[13]!=0xf7)return false;
    for(unsigned s=0;s<SONICELL_SECTION_COUNT;s++){
        unsigned sum=message[7]+message[8]+message[9]+message[10]+message[11];
        uint8_t max=s==SONICELL_SECTION_CHORUS?SONICELL_CHORUS_TYPE_MAX:SONICELL_MFX_TYPE_MAX;
        if(memcmp(message+7,addresses[s],4u)!=0)continue;
        if(message[11]>max || message[12]!=(uint8_t)((128u-(sum&0x7f))&0x7f))return false;
        *section=s;*type=message[11];return true;
    }
    return false;
}

size_t sonicell_effect_type_turn(uint8_t types[SONICELL_SECTION_COUNT], unsigned section, int delta,
                                 uint8_t *out, size_t capacity, uint8_t device_id)
{
    int max_type, next;
    size_t n;
    if (!types || section >= SONICELL_SECTION_COUNT) return 0u;
    max_type = section == SONICELL_SECTION_CHORUS ? (int)SONICELL_CHORUS_TYPE_MAX : (int)SONICELL_MFX_TYPE_MAX;
    if (types[section] > (uint8_t)max_type) types[section] = 0u;
    next = ((int)types[section] + (delta % (max_type + 1)) + (max_type + 1)) % (max_type + 1);
    n = sonicell_effect_type_build(out, capacity, device_id, section, (uint8_t)next);
    if (n) types[section] = (uint8_t)next;
    return n;
}


bool sonicell_effect_param_address(unsigned section, unsigned parameter, uint8_t address[4])
{
    static const uint8_t bases[SONICELL_SECTION_COUNT][3] = {
        {0x10,0x00,0x02}, {0x10,0x00,0x08}, {0x10,0x00,0x0a}, {0x10,0x00,0x04}
    };
    if (!address || section >= SONICELL_SECTION_COUNT || parameter >= SONICELL_EFFECT_PARAM_ADDRESS_COUNT) return false;
    unsigned offset = (section == SONICELL_SECTION_CHORUS ? 0x04u : 0x11u) + parameter * 4u;
    unsigned low = offset & 0x7fu;
    unsigned carry = offset >> 7;
    address[0]=bases[section][0];
    address[1]=bases[section][1];
    address[2]=(uint8_t)(bases[section][2] + carry);
    address[3]=(uint8_t)low;
    return true;
}

size_t sonicell_effect_param_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, unsigned parameter, int32_t value)
{
    uint8_t address[4], data[4];
    if (value < SONICELL_EFFECT_PARAM_MIN || value > SONICELL_EFFECT_PARAM_MAX ||
        !sonicell_effect_param_address(section,parameter,address)) return 0u;
    uint32_t encoded=(uint32_t)(value+32768);
    data[0]=(uint8_t)((encoded>>12)&0x0f); data[1]=(uint8_t)((encoded>>8)&0x0f);
    data[2]=(uint8_t)((encoded>>4)&0x0f); data[3]=(uint8_t)(encoded&0x0f);
    return sonicell_dt1_build(out,capacity,device_id,address,data,4u);
}

size_t sonicell_effect_param_request_build(uint8_t *out, size_t capacity, uint8_t device_id, unsigned section, unsigned parameter)
{
    uint8_t address[4];
    static const uint8_t size[4]={0,0,0,4};
    if(!sonicell_effect_param_address(section,parameter,address))return 0u;
    return sonicell_rq1_build(out,capacity,device_id,address,size);
}

bool sonicell_effect_param_response_parse(const uint8_t *message,size_t length,unsigned *section,unsigned *parameter,int32_t *value)
{
    if(!message || !section || !parameter || !value || length!=17u ||
       message[0]!=0xf0 || message[1]!=0x41 || message[5]!=0x25 || message[6]!=0x12 || message[16]!=0xf7) return false;
    for(unsigned s=0;s<SONICELL_SECTION_COUNT;s++) for(unsigned p=0;p<SONICELL_EFFECT_PARAM_ADDRESS_COUNT;p++) {
        uint8_t address[4]; unsigned sum=0;
        if(!sonicell_effect_param_address(s,p,address) || memcmp(message+7,address,4u)!=0) continue;
        for(unsigned i=0;i<4u;i++){if(message[11+i]>0x0f)return false;sum+=address[i]+message[11+i];}
        if(message[15]!=(uint8_t)((128u-(sum&0x7f))&0x7f))return false;
        uint32_t raw=((uint32_t)message[11]<<12)|((uint32_t)message[12]<<8)|((uint32_t)message[13]<<4)|message[14];
        *section=s; *parameter=p; *value=(int32_t)raw-32768;
        return *value>=SONICELL_EFFECT_PARAM_MIN && *value<=SONICELL_EFFECT_PARAM_MAX;
    }
    return false;
}



bool sonicell_effect_param_response_decode(const uint8_t *message,size_t length,const uint8_t effect_types[SONICELL_SECTION_COUNT],unsigned *section,unsigned *parameter,int16_t *value)
{
    unsigned s=0u,p=0u;
    int32_t wire=0,semantic=0;
    sonicell_mfx_param_info_t info;
    if(!effect_types||!section||!parameter||!value||
       !sonicell_effect_param_response_parse(message,length,&s,&p,&wire)||
       p>=SONICELL_EFFECT_PARAM_COUNT||
       !sonicell_effect_param_info(s,effect_types[s],p,&info)||
       !sonicell_mfx_param_decode_wire(&info,wire,&semantic)||
       semantic<INT16_MIN||semantic>INT16_MAX||
       !sonicell_mfx_param_value_valid(&info,semantic))return false;
    *section=s;
    *parameter=p;
    *value=(int16_t)semantic;
    return true;
}

unsigned sonicell_effect_param_count(unsigned section,unsigned effect_type)
{
    sonicell_mfx_param_info_t info;
    unsigned count=0u;
    if(section>=SONICELL_SECTION_COUNT||section==SONICELL_SECTION_CHORUS)return 0u;
    while(count<SONICELL_EFFECT_PARAM_COUNT &&
          sonicell_effect_param_info(section,effect_type,count,&info))count++;
    return count;
}

size_t sonicell_effect_param_bulk_request_build(uint8_t *out,size_t capacity,uint8_t device_id,unsigned section,unsigned effect_type)
{
    uint8_t address[4],size[4];
    sonicell_mfx_param_info_t info;
    unsigned count=0u;
    if(section>=SONICELL_SECTION_COUNT||section==SONICELL_SECTION_CHORUS)return 0u;
    while(count<SONICELL_EFFECT_PARAM_COUNT&&sonicell_effect_param_info(section,effect_type,count,&info))count++;
    if(!count||count>SONICELL_EFFECT_PARAM_COUNT||!sonicell_effect_param_address(section,0u,address))return 0u;
    /* Roland RQ1 size is a four-byte 7-bit quantity: exact documented
       parameter count multiplied by four wire bytes per parameter. */
    unsigned bytes=count*4u;
    size[0]=(uint8_t)((bytes>>21)&0x7fu);
    size[1]=(uint8_t)((bytes>>14)&0x7fu);
    size[2]=(uint8_t)((bytes>>7)&0x7fu);
    size[3]=(uint8_t)(bytes&0x7fu);
    return sonicell_rq1_build(out,capacity,device_id,address,size);
}

bool sonicell_effect_param_bulk_response_parse(const uint8_t *message,size_t length,unsigned section,unsigned effect_type,int16_t values[SONICELL_EFFECT_PARAM_COUNT],uint32_t *valid_mask)
{
    uint8_t address[4];
    unsigned count=sonicell_effect_param_count(section,effect_type),sum=0u;
    uint32_t mask=0u;
    sonicell_mfx_param_info_t info;
    if(!message||!values||!valid_mask||!count||
       !sonicell_effect_param_address(section,0u,address))return false;
    /* DT1 frame: 7-byte header + 4-byte address + 4*count data +
       checksum + F7. Reject oversized legacy 32-slot responses. */
    size_t expected=13u+4u*count;
    if(length!=expected||message[0]!=0xf0u||message[1]!=0x41u||message[5]!=0x25u||
       message[6]!=0x12u||message[length-1u]!=0xf7u||
       memcmp(message+7u,address,4u)!=0)return false;
    for(unsigned i=0;i<4u;i++)sum+=address[i];
    for(unsigned i=0;i<count*4u;i++){
        if(message[11u+i]>0x0fu)return false;
        sum+=message[11u+i];
    }
    if(message[11u+count*4u]!=(uint8_t)((128u-(sum&0x7fu))&0x7fu))return false;
    for(unsigned p=0;p<SONICELL_EFFECT_PARAM_COUNT;p++)values[p]=0;
    for(unsigned p=0;p<count;p++){
        unsigned o=11u+p*4u;
        int32_t raw=((int32_t)message[o]<<12)|((int32_t)message[o+1u]<<8)|
                    ((int32_t)message[o+2u]<<4)|(int32_t)message[o+3u];
        int32_t semantic;
        if(!sonicell_effect_param_info(section,effect_type,p,&info)||
           !sonicell_mfx_param_decode_wire(&info,raw-32768,&semantic)||
           semantic<INT16_MIN||semantic>INT16_MAX||
           !sonicell_mfx_param_value_valid(&info,semantic))return false;
        values[p]=(int16_t)semantic;
        mask|=(uint32_t)(1u<<p);
    }
    *valid_mask=mask;
    return true;
}

unsigned sonicell_effect_param_mode_peer(unsigned effect_type,unsigned mode_parameter,int16_t mode_value)
{
    if(mode_value!=0&&mode_value!=1)return SONICELL_EFFECT_PARAM_COUNT;
    (void)effect_type; (void)mode_parameter; (void)mode_value;
    return SONICELL_EFFECT_PARAM_COUNT;
}

uint32_t sonicell_effect_param_peer_refresh_mask(unsigned effect_type,
    const int16_t old_values[SONICELL_EFFECT_PARAM_COUNT],uint32_t old_valid_mask,
    const int16_t new_values[SONICELL_EFFECT_PARAM_COUNT],uint32_t new_valid_mask)
{
    uint32_t refresh=0u;
    if(!old_values||!new_values)return 0u;
    for(unsigned p=0;p<SONICELL_EFFECT_PARAM_COUNT;p++){
        uint32_t parameter_bit=UINT32_C(1)<<p;
        if(!(new_valid_mask&parameter_bit))continue;
        if((old_valid_mask&parameter_bit)&&old_values[p]==new_values[p])continue;
        unsigned peer=sonicell_effect_param_mode_peer(effect_type,p,new_values[p]);
        if(peer<SONICELL_EFFECT_PARAM_COUNT&&!(new_valid_mask&(uint16_t)(1u<<peer)))
            refresh|=(UINT32_C(1)<<peer);
    }
    return refresh;
}

bool sonicell_effect_param_is_active(unsigned effect_type,unsigned parameter,const int16_t values[SONICELL_EFFECT_PARAM_COUNT],uint32_t valid_mask)
{
    if(!values||parameter>=SONICELL_EFFECT_PARAM_COUNT)return false;
    (void)effect_type; (void)valid_mask;
    return true;
}

bool sonicell_mfx_output_address(unsigned section,unsigned parameter,uint8_t address[4])
{
 static const uint8_t bases[3][3]={{0x10,0x00,0x02},{0x10,0x00,0x08},{0x10,0x00,0x0a}};
 if(!address||section>=3u||parameter>=SONICELL_MFX_OUTPUT_COUNT)return false;
 address[0]=bases[section][0];address[1]=bases[section][1];address[2]=bases[section][2];address[3]=(uint8_t)(1u+parameter);return true;
}
size_t sonicell_mfx_output_build(uint8_t *out,size_t capacity,uint8_t device_id,unsigned section,unsigned parameter,uint8_t value)
{
 uint8_t address[4];if(value>127u||!sonicell_mfx_output_address(section,parameter,address))return 0u;
 return sonicell_dt1_build(out,capacity,device_id,address,&value,1u);
}
size_t sonicell_mfx_output_request_build(uint8_t *out,size_t capacity,uint8_t device_id,unsigned section,unsigned parameter)
{
    uint8_t address[4];
    static const uint8_t size[4]={0,0,0,1};
    if(!sonicell_mfx_output_address(section,parameter,address))return 0u;
    return sonicell_rq1_build(out,capacity,device_id,address,size);
}
bool sonicell_mfx_output_response_parse(const uint8_t *message,size_t length,unsigned *section,unsigned *parameter,uint8_t *value)
{
 if(!message||!section||!parameter||!value||length!=14u||message[0]!=0xf0||message[1]!=0x41||message[5]!=0x25||message[6]!=0x12||message[13]!=0xf7||message[11]>127u)return false;
 for(unsigned s=0;s<3u;s++)for(unsigned p=0;p<SONICELL_MFX_OUTPUT_COUNT;p++){
  uint8_t address[4];if(!sonicell_mfx_output_address(s,p,address)||memcmp(message+7,address,4u)!=0)continue;
  unsigned sum=address[0]+address[1]+address[2]+address[3]+message[11];
  if(message[12]!=(uint8_t)((128u-(sum&0x7fu))&0x7fu))return false;
  *section=s;*parameter=p;*value=message[11];return true;
 }return false;
}

size_t sonicell_mfx_sources_build(uint8_t *out, size_t capacity, uint8_t device_id)
{
    static const uint8_t addresses[4][4] = {
        {0x10, 0x00, 0x00, 0x30}, /* MFX1 source */
        {0x10, 0x00, 0x00, 0x31}, /* MFX2 source */
        {0x10, 0x00, 0x00, 0x32}, /* MFX3 source */
        {0x10, 0x00, 0x00, 0x33}  /* Performance Chorus source */
    };
    static const uint8_t performance_source = 0x00;
    size_t used = 0;

    if (!out || capacity < SONICELL_SOURCE_MESSAGES_MAX) return 0u;
    for (size_t i = 0; i < 4u; ++i) {
        size_t n = sonicell_dt1_build(out + used, capacity - used, device_id,
                                      addresses[i], &performance_source, 1u);
        if (!n) return 0u;
        used += n;
    }
    return used;
}


enum {
    DISC_EQ_LOW_FREQ=1, DISC_EQ_Q, DISC_EQ_HIGH_FREQ, DISC_FILTER_TYPE,
    DISC_FILTER_SLOPE, DISC_ON_OFF, DISC_WAVE, DISC_LOW_BOOST_WIDTH,
    DISC_SIMPLE_FILTER, DISC_POLARITY, DISC_PHASER_MODE, DISC_INFINITE_MODE,
    DISC_VOWEL, DISC_SPEAKER, DISC_MIC, DISC_SLOW_FAST, DISC_INVERSE_SYNCHRO,
    DISC_LEGATO_SLASH, DISC_OUTPUT_MODE, DISC_AMP_TYPE,
    DISC_PREAMP_TYPE, DISC_PREAMP_GAIN, DISC_RATIO, DISC_GATE_MODE,
    DISC_PHASE, DISC_FEEDBACK_MODE, DISC_NUM_NOTE, DISC_NOTE_VALUE,
    DISC_TAPE_MODE, DISC_WP_TYPE, DISC_DISC_NOISE, DISC_HUM_FREQ, DISC_DISC_TYPE,
    DISC_REVERB_TYPE, DISC_GATED_REVERB_TYPE, DISC_AUTO_WAH_FILTER,
    DISC_MLT_STAGE_PHASER_MODE, DISC_EQ_MID_FREQ
};
/* SonicCell SysEx uses one-based enum indexes for these selectable values. */
static const char mfx_label_pool[] =
    "200 Hz\0"
    "400 Hz\0"
    "0.5\0"
    "1.0\0"
    "2.0\0"
    "4.0\0"
    "8.0\0"
    "2 kHz\0"
    "4 kHz\0"
    "8 kHz\0"
    "LPF\0"
    "BPF\0"
    "HPF\0"
    "NOTCH\0"
    "-12 dB\0"
    "-24 dB\0"
    "-36 dB\0"
    "OFF\0"
    "ON\0"
    "TRI\0"
    "SQR\0"
    "SIN\0"
    "SAW1\0"
    "SAW2\0"
    "WIDE\0"
    "MID\0"
    "NARROW\0"
    "UP\0"
    "DOWN\0"
    "4-STAGE\0"
    "8-STAGE\0"
    "12-STAGE\0"
    "1\0"
    "2\0"
    "3\0"
    "4\0"
    "a\0"
    "e\0"
    "i\0"
    "o\0"
    "u\0"
    "SMALL 1\0"
    "SMALL 2\0"
    "MIDDLE\0"
    "JC-120\0"
    "BUILT 1\0"
    "BUILT 2\0"
    "BUILT 3\0"
    "BUILT 4\0"
    "BUILT 5\0"
    "BG 1\0"
    "BG 2\0"
    "MS 1\0"
    "MS 2\0"
    "METAL\0"
    "2-STACK\0"
    "3-STACK\0"
    "SLOW\0"
    "FAST\0"
    "INVERSE\0"
    "SYNCHRO\0"
    "LEGATO\0"
    "SLASH\0"
    "SPEAKER\0"
    "PHONES\0"
    "SMALL\0"
    "BUILT-IN\0"
    "CLEAN TWIN\0"
    "MATCH DRIVE\0"
    "BG LEAD\0"
    "MS1959I\0"
    "MS1959II\0"
    "SLDN LEAD\0"
    "METAL 5150\0"
    "METAL LEAD\0"
    "OD-1\0"
    "OD-2 TURBO\0"
    "DISTORTION\0"
    "FUZZ\0"
    "LOW\0"
    "HIGH\0"
    "1.5:1\0"
    "2:1\0"
    "4:1\0"
    "100:1\0"
    "GATE\0"
    "DUCK\0"
    "NORMAL\0"
    "CROSS\0"
    "MSEC\0"
    "NOTE\0"
    "1/64T\0"
    "1/64\0"
    "1/32T\0"
    "1/32\0"
    "1/32D\0"
    "1/16T\0"
    "1/16\0"
    "1/16D\0"
    "1/8T\0"
    "1/8\0"
    "1/8D\0"
    "1/4T\0"
    "1/4\0"
    "1/4D\0"
    "1/2T\0"
    "1/2\0"
    "1/2D\0"
    "1/1T\0"
    "1/1\0"
    "1/1D\0"
    "2/1T\0"
    "2/1\0"
    "S\0"
    "M\0"
    "L\0"
    "S+M\0"
    "S+L\0"
    "M+L\0"
    "S+M+L\0"
    "WHITE\0"
    "PINK\0"
    "LP\0"
    "EP\0"
    "SP\0"
    "RND\0"
    "50 Hz\0"
    "60 Hz\0"
    "ROOM1\0"
    "ROOM2\0"
    "STAGE1\0"
    "STAGE2\0"
    "HALL1\0"
    "HALL2\0"
    "REVERSE\0"
    "SWEEP1\0"
    "SWEEP2\0"
    "16-STAGE\0"
    "20-STAGE\0"
    "24-STAGE\0"
;
static const uint8_t mfx_discrete_label_starts[38] = {0,2,7,10,14,17,19,24,27,30,32,35,39,44,60,63,65,67,69,71,75,88,91,95,97,99,101,103,125,132,134,138,140,143,149,153,155,161};
static const uint8_t mfx_discrete_label_offsets_packed[202] = {
    0, 28, 224, 128, 4, 22, 104, 224, 129, 8, 40, 184, 64, 3, 14, 60, 0, 97, 68, 19, 84, 108, 241, 133, 24, 102, 168, 225, 198, 28, 120, 244, 17, 200, 22, 52, 240, 128, 200, 34, 144, 96, 2, 74, 42, 171, 180, 242, 74, 44, 179, 212, 114, 75, 46, 187, 12, 179, 140, 52, 217, 132, 147, 78, 60, 249, 4, 100, 208, 66, 16, 85, 180, 209, 72, 169, 172, 210, 202, 74, 48, 213, 212, 83, 81, 76, 73, 165, 85, 88, 103, 109, 52, 146, 52, 112, 237, 117, 216, 99, 151, 129, 166, 90, 109, 192, 21, 7, 221, 118, 224, 45, 67, 94, 122, 239, 205, 119, 95, 127, 2, 30, 184, 208, 129, 14, 82, 152, 161, 135, 36, 166, 248, 34, 141, 58, 2, 89, 228, 146, 80, 82, 153, 165, 151, 98, 158, 201, 38, 156, 117, 234, 233, 231, 160, 136, 50, 234, 40, 164, 146, 90, 170, 169, 167, 164, 170, 250, 170, 172, 181, 226, 202, 171, 176, 175, 202, 90, 43, 178, 206, 82, 187, 173, 184, 232, 30, 232, 174, 189, 253, 210, 128, 3, 36, 152, 128, 66, 112, 195, 22, 3
};
static uint16_t mfx_discrete_label_offset(uint8_t id,unsigned index)
{
    if(!id||id>=sizeof mfx_discrete_label_starts/sizeof mfx_discrete_label_starts[0] ||
       index>=(unsigned)mfx_discrete_label_starts[id]-(unsigned)mfx_discrete_label_starts[id-1u])return UINT16_MAX;
    unsigned n=(unsigned)mfx_discrete_label_starts[id-1u]+index,bit=n*10u,byte=bit>>3,shift=bit&7u;
    if(byte>=sizeof mfx_discrete_label_offsets_packed)return UINT16_MAX;
    uint32_t word=mfx_discrete_label_offsets_packed[byte];
    if(byte+1u<sizeof mfx_discrete_label_offsets_packed)word|=(uint32_t)mfx_discrete_label_offsets_packed[byte+1u]<<8;
    if(byte+2u<sizeof mfx_discrete_label_offsets_packed)word|=(uint32_t)mfx_discrete_label_offsets_packed[byte+2u]<<16;
    uint16_t offset=(uint16_t)((word>>shift)&0x03ffu);
    return offset<sizeof mfx_label_pool?offset:UINT16_MAX;
}
static const int16_t mfx_discrete_values[178] = {
    1, 2, 5, 10, 20, 40, 80, 1, 2, 3, 0, 1, 2, 3, -12, -24, 
    -36, 0, 1, 0, 1, 2, 3, 4, 0, 1, 2, 0, 1, 2, 0, 1, 
    0, 1, 2, 1, 2, 3, 4, 0, 1, 2, 3, 4, 0, 1, 2, 3, 
    4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 1, 2, 3, 0, 
    1, 0, 1, 0, 1, 0, 1, 0, 1, 2, 3, 0, 1, 2, 3, 4, 
    5, 6, 7, 8, 9, 10, 11, 12, 0, 1, 2, 0, 1, 2, 3, 0, 
    1, 0, 1, 0, 1, 0, 1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 
    9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 0, 1, 2, 
    3, 4, 5, 6, 0, 1, 0, 1, 2, 3, 50, 60, 0, 1, 2, 0, 
    1, 2, 3, 4, 5, 0, 1, 2, 3, 0, 1, 0, 1, 2, 3, 4, 
    5,
    200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000
};
static const uint8_t mfx_discrete_starts[39] = {
    0, 0, 2, 7, 10, 14, 17, 19, 24, 27, 30, 32, 35, 39, 44, 60,
    63, 65, 67, 69, 71, 75, 88, 91, 95, 97, 99, 101, 103, 125, 132, 134,
    138, 140, 143, 149, 153, 155, 161
};
static const uint8_t mfx_discrete_counts[39] = {
    0, 2, 5, 3, 4, 3, 2, 5, 3, 3, 2, 3, 4, 5, 16, 3,
    2, 2, 2, 2, 4, 13, 3, 4, 2, 2, 2, 2, 22, 7, 2, 4,
    2, 3, 6, 4, 2, 6, 17
};
static bool mfx_discrete_list(uint8_t id,const int16_t **values_out,uint8_t *count)
{
    if(!values_out||!count||!id||id>=39u||!mfx_discrete_counts[id])return false;
    *values_out=&mfx_discrete_values[mfx_discrete_starts[id]];
    *count=mfx_discrete_counts[id];
    return true;
}
#define MFX_INFO(lo,hi,st,sc,dp,fmt,u) {(int16_t)(lo),(int16_t)(hi),(uint8_t)(st),(uint8_t)(sc),(uint8_t)(dp),(uint8_t)(fmt),(uint8_t)(u),0}
#define MFX_ENUM(id) {0,0,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE,(uint8_t)(id)}
#define MI MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE)
#define DB15 MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB)
#define RATE10 MFX_INFO(5,1000,1,100,2,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_HZ)
#define MS100 MFX_INFO(0,1000,1,10,1,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_MS)

static const sonicell_mfx_param_info_t mfx_defs[] = {
{0,0,0,1,0,0,0,0},
MFX_ENUM(DISC_EQ_LOW_FREQ),
DB15,
MFX_ENUM(DISC_EQ_MID_FREQ),
MFX_ENUM(DISC_EQ_Q),
MFX_ENUM(DISC_EQ_HIGH_FREQ),
MI,
MFX_INFO(-60,4,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
MFX_ENUM(DISC_ON_OFF),
MFX_INFO(50,125,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
MFX_INFO(0,12,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
MFX_ENUM(DISC_LOW_BOOST_WIDTH),
MFX_ENUM(DISC_FILTER_TYPE),
MFX_ENUM(DISC_FILTER_SLOPE),
MFX_ENUM(DISC_WAVE),
RATE10,
MFX_ENUM(DISC_SIMPLE_FILTER),
MFX_ENUM(DISC_POLARITY),
MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DEG),
MFX_ENUM(DISC_VOWEL),
MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
MFX_ENUM(DISC_SPEAKER),
MFX_ENUM(DISC_MIC),
MFX_ENUM(DISC_PHASER_MODE),
MFX_ENUM(DISC_INVERSE_SYNCHRO),
MFX_INFO(-98,98,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PERCENT),
MFX_INFO(10,2000,1,100,2,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_HZ),
MFX_ENUM(DISC_MLT_STAGE_PHASER_MODE),
MFX_ENUM(DISC_INFINITE_MODE),
MFX_INFO(-100,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_BALANCE),
MFX_ENUM(DISC_SLOW_FAST),
MFX_INFO(0,15,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_INFO(0,10,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MS100,
MFX_ENUM(DISC_OUTPUT_MODE),
MFX_INFO(0,20,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_INFO(-20,20,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_ENUM(DISC_AMP_TYPE),
MFX_ENUM(DISC_PREAMP_TYPE),
MFX_ENUM(DISC_PREAMP_GAIN),
MFX_INFO(0,18,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
MFX_ENUM(DISC_RATIO),
MFX_ENUM(DISC_GATE_MODE),
MFX_INFO(0,1300,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_MS),
MFX_INFO(0,2600,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_MS),
MFX_INFO(0,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
MFX_ENUM(DISC_PHASE),
MFX_ENUM(DISC_FEEDBACK_MODE),
MFX_ENUM(DISC_NUM_NOTE),
MFX_ENUM(DISC_NOTE_VALUE),
MFX_INFO(0,5,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_INFO(1,9,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_INFO(1,6,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_ENUM(DISC_TAPE_MODE),
MFX_ENUM(DISC_WP_TYPE),
MFX_ENUM(DISC_DISC_NOISE),
MFX_ENUM(DISC_HUM_FREQ),
MFX_ENUM(DISC_DISC_TYPE),
MFX_ENUM(DISC_REVERB_TYPE),
MFX_ENUM(DISC_GATED_REVERB_TYPE),
MFX_INFO(-24,12,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
MFX_INFO(-100,100,2,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
};
#undef MFX_INFO
#undef MFX_ENUM
#undef MI
#undef DB15
#undef RATE10
#undef MS100
static const uint8_t mfx_ids_packed[535] = {
    64, 32, 12, 2, 49, 8, 68, 33, 24, 130, 32, 8, 130, 32, 8, 132,
    113, 28, 7, 98, 32, 6, 98, 24, 137, 178, 8, 130, 193, 52, 134, 161,
    32, 206, 99, 24, 134, 97, 24, 134, 97, 24, 134, 97, 24, 134, 97, 24,
    6, 100, 52, 142, 177, 28, 134, 33, 8, 6, 100, 24, 70, 244, 24, 146,
    32, 24, 136, 49, 77, 143, 129, 24, 148, 32, 84, 134, 117, 25, 134, 129,
    25, 143, 145, 25, 154, 33, 8, 6, 102, 60, 70, 102, 104, 155, 33, 8,
    6, 103, 60, 134, 97, 84, 130, 96, 116, 158, 97, 84, 130, 96, 24, 70,
    36, 8, 159, 97, 24, 134, 97, 24, 134, 97, 24, 134, 97, 24, 134, 1,
    25, 130, 0, 26, 206, 99, 8, 130, 225, 60, 134, 32, 24, 85, 85, 85,
    85, 85, 85, 85, 85, 85, 85, 85, 85, 134, 97, 24, 134, 97, 24, 134,
    97, 24, 134, 97, 24, 224, 243, 132, 198, 243, 132, 134, 97, 128, 200, 243,
    24, 134, 241, 60, 134, 97, 136, 130, 96, 64, 195, 248, 24, 146, 32, 124,
    6, 52, 140, 143, 33, 105, 130, 240, 25, 208, 48, 62, 134, 164, 109, 130,
    240, 25, 227, 99, 148, 102, 249, 25, 227, 99, 60, 134, 244, 25, 227, 99,
    72, 130, 240, 25, 208, 48, 62, 134, 68, 10, 194, 103, 64, 195, 248, 24,
    146, 70, 10, 194, 103, 64, 195, 248, 24, 146, 182, 145, 130, 240, 25, 195,
    248, 24, 210, 248, 24, 210, 103, 12, 227, 99, 72, 218, 248, 24, 146, 246,
    25, 195, 248, 24, 146, 182, 141, 143, 33, 105, 219, 103, 24, 167, 32, 84,
    134, 113, 10, 66, 101, 24, 6, 114, 10, 66, 101, 24, 6, 114, 10, 66,
    101, 32, 168, 97, 164, 134, 97, 24, 8, 98, 93, 134, 81, 25, 134, 42,
    8, 134, 97, 172, 170, 32, 24, 6, 107, 24, 198, 103, 180, 45, 12, 199,
    218, 43, 8, 159, 225, 194, 218, 91, 9, 194, 103, 200, 237, 172, 189, 114,
    59, 107, 111, 37, 8, 159, 33, 183, 179, 220, 206, 177, 246, 202, 207, 108,
    72, 130, 224, 186, 174, 246, 26, 134, 33, 8, 159, 225, 186, 174, 171, 189,
    134, 97, 24, 130, 240, 25, 174, 235, 186, 218, 91, 85, 85, 101, 24, 134,
    33, 8, 70, 171, 189, 149, 209, 182, 173, 246, 86, 149, 97, 8, 46, 21,
    106, 175, 97, 24, 134, 32, 124, 134, 235, 186, 218, 107, 24, 6, 41, 8,
    159, 209, 134, 218, 91, 9, 194, 103, 184, 161, 246, 86, 130, 240, 25, 183,
    97, 8, 66, 85, 85, 180, 97, 24, 134, 81, 67, 3, 254, 26, 249, 107,
    232, 175, 33, 8, 159, 97, 215, 208, 32, 8, 159, 81, 67, 131, 97, 124,
    70, 40, 124, 134, 97, 236, 134, 97, 24, 134, 97, 24, 159, 225, 255, 173,
    38, 8, 159, 225, 255, 173, 86, 25, 254, 223, 106, 149, 33, 8, 159, 225,
    251, 190, 239, 251, 190, 239, 251, 190, 239, 251, 190, 207, 143, 198, 43, 8,
    159, 209, 143, 163, 32, 124, 6
};
static const uint8_t mfx_cnt_packed[42] = {
    96, 41, 101, 214, 45, 171, 149, 197, 20, 58, 214, 24, 8, 23, 84, 139,
    33, 132, 22, 107, 171, 61, 99, 16, 130, 230, 156, 149, 30, 100, 14, 194,
    214, 82, 114, 16, 29, 210, 16, 132, 232, 0
};
static const uint8_t mfx_off_packed[83] = {
    0, 4, 192, 128, 5, 32, 152, 16, 3, 18, 77, 96, 81, 134, 26, 117,
    4, 178, 200, 36, 154, 192, 98, 11, 47, 204, 112, 115, 206, 61, 1, 49,
    132, 17, 72, 40, 193, 180, 211, 81, 84, 125, 197, 214, 94, 129, 29, 246,
    216, 101, 167, 181, 70, 219, 110, 198, 61, 231, 157, 123, 250, 33, 136, 33,
    138, 53, 10, 185, 36, 149, 98, 202, 169, 103, 160, 133, 74, 170, 169, 170,
    186, 10, 11
};
static uint8_t mfx_id_at(uint16_t index)
{
    unsigned bit=(unsigned)index*6u,byte=bit>>3,shift=bit&7u;
    uint16_t word=mfx_ids_packed[byte];
    if(shift>2u)word|=(uint16_t)mfx_ids_packed[byte+1u]<<8;
    return (uint8_t)((word>>shift)&0x3fu);
}
static uint16_t mfx_offset_at(uint8_t effect)
{
    unsigned bit=(unsigned)effect*10u,byte=bit>>3,shift=bit&7u;
    uint16_t word=(uint16_t)mfx_off_packed[byte]|((uint16_t)mfx_off_packed[byte+1u]<<8);
    return (uint16_t)((word>>shift)&0x03ffu);
}
static uint8_t mfx_count_at(uint8_t effect)
{
    unsigned bit=(unsigned)effect*5u,byte=bit>>3,shift=bit&7u;
    uint16_t word=(uint16_t)mfx_cnt_packed[byte]|((uint16_t)mfx_cnt_packed[byte+1u]<<8);
    return (uint8_t)((word>>shift)&0x1fu);
}
bool sonicell_mfx_param_info(unsigned e,unsigned p,sonicell_mfx_param_info_t *i)
{
    if(!i||!e||e>20u)return false;
    /* Effect 10 is appended outside the original compact 01-09 metadata
       tables, whose packed offset table has no effect-10 entry. */
    if(e==10u){
        switch(p){
        case 0u: *i=mfx_defs[22]; return true; /* 16 speaker types */
        case 1u: *i=mfx_defs[23]; return true; /* mic positions 1, 2, 3 */
        case 2u: case 3u: case 4u: *i=mfx_defs[6]; return true;
        default: return false;
        }
    }
    if(p>=mfx_count_at((uint8_t)e))return false;
    uint8_t n=mfx_id_at((uint16_t)(mfx_offset_at((uint8_t)e)+p));
    if(!n||n>=sizeof mfx_defs/sizeof mfx_defs[0])return false;
    *i=mfx_defs[n];
    /* Auto Wah exposes only LPF/BPF; the shared simple-filter enum used by
       chorus/flanger effects (OFF/LPF/HPF) is not valid for this parameter. */
    if(e==1u){
        /* EQUALIZER parameter order: Low Freq, Low Gain, Mid1 Freq/Gain/Q,
           Mid2 Freq/Gain/Q, High Freq, High Gain, Level. The packed generic
           metadata was misaligned from parameter 4 onward. */
        if(p==1u || p==3u || p==6u || p==9u){
            *i=mfx_defs[2]; /* -15..+15 dB */
        }else if(p==2u || p==5u){
            *i=mfx_defs[3]; /* Mid-band frequency: 17 discrete SonicCell values */
            i->discrete_id=DISC_EQ_MID_FREQ;
        }else if(p==4u || p==7u){
            *i=mfx_defs[4]; /* Mid-band Q choices */
        }else if(p==8u){
            *i=mfx_defs[5]; /* High-band frequency choices */
        }
    }
    if(e==8u){
        /* AUTO WAH (Roland SonicCell Owner's Manual, effect 08):
           Filter Type, Manual, Peak, Sens, Polarity, Rate, Depth, Phase,
           Low Gain, High Gain, Level. Override every slot explicitly so
           packed shared metadata cannot shift the controls onto one another. */
        switch(p){
        case 0u: *i=mfx_defs[16]; i->discrete_id=DISC_AUTO_WAH_FILTER; break;
        case 1u: case 2u: case 3u: case 6u: case 10u: *i=mfx_defs[6]; break;
        case 4u: *i=mfx_defs[17]; break;
        case 5u: *i=mfx_defs[15]; break;
        case 7u: *i=mfx_defs[18]; break;
        case 8u: case 9u: *i=mfx_defs[2]; break;
        default: break;
        }
    }
    if(e==16u&&p==16u){
        /* Restore the historical STEP RING MOD correction: parameter 17 is
           Rate, not the generic packed placeholder. */
        *i=mfx_defs[15];
    }
    if(e==16u&&p==20u){
        /* STEP RING MOD parameter 21 is continuous Balance (0..100). */
        *i=mfx_defs[31];
    }
    if(e==6u){
        /* STEP FILTER (Owner's Manual p.195): after the sixteen step values,
           the documented order is Rate, Attack, Filter Type, Filter Slope,
           Filter Resonance, Filter Gain Level, Output Level. The packed map
           had these final slots shifted onto unrelated shared definitions. */
        if(p==16u){*i=mfx_defs[15];}
        else if(p==17u){*i=mfx_defs[6];}
        else if(p==18u)i->discrete_id=DISC_FILTER_TYPE;
        else if(p==19u)i->discrete_id=DISC_FILTER_SLOPE;
        else if(p==20u){*i=mfx_defs[6];}
        else if(p==21u){*i=mfx_defs[10];}
        else if(p==22u){*i=mfx_defs[6];}
    }
    return true;
}



static const uint16_t sonicell_chorus_param_map[22]={
    (40u<<6)|15u,(41u<<6)|6u,(99u<<6)|35u,(100u<<6)|6u,(47u<<6)|18u,(33u<<6)|16u,(35u<<6)|3u,
    (174u<<6)|45u,(146u<<6)|45u,(147u<<6)|45u,(100u<<6)|26u,(179u<<6)|6u,(177u<<6)|6u,(178u<<6)|6u,(151u<<6)|47u,
    (206u<<6)|33u,(11u<<6)|6u,(100u<<6)|6u,(152u<<6)|6u,(40u<<6)|6u,(41u<<6)|6u,(153u<<6)|6u
};
static uint16_t sonicell_chorus_param_entry(unsigned type,unsigned parameter)
{
    unsigned base,count;
    if(type==1u){base=0u;count=7u;}
    else if(type==2u){base=7u;count=8u;}
    else if(type==3u){base=15u;count=7u;}
    else return 0u;
    if(parameter>=count)return 0u;
    return sonicell_chorus_param_map[base+parameter];
}
uint8_t sonicell_effect_param_label_id(unsigned section,unsigned type,unsigned parameter)
{
    if(section!=SONICELL_SECTION_CHORUS)return 0u;
    return (uint8_t)(sonicell_chorus_param_entry(type,parameter)>>6);
}
bool sonicell_effect_param_info(unsigned section,unsigned type,unsigned parameter,sonicell_mfx_param_info_t *info)
{
    if(!info||section>=SONICELL_SECTION_COUNT)return false;
    if(section!=SONICELL_SECTION_CHORUS)return sonicell_mfx_param_info(type,parameter,info);
    uint16_t entry=sonicell_chorus_param_entry(type,parameter);
    uint8_t id=(uint8_t)(entry&0x3fu);
    if(!id||id>=sizeof mfx_defs/sizeof mfx_defs[0])return false;
    *info=mfx_defs[id];
    if(type==2u&&parameter<3u){info->minimum=200;info->maximum=1000;info->scale=1;info->decimals=0;}
    if(type==3u&&parameter==0u)info->maximum=7;
    return true;
}

/* DT1 first removes Roland's 0x8000 transport bias. Continuous MFX
   parameters whose documented minimum is negative then use a second,
   parameter-range offset on the wire: wire zero represents the documented
   minimum (e.g. SPECTRUM -15 dB), not semantic zero. Discrete enum values
   are already native indexes/values and must never receive this offset. */
bool sonicell_mfx_param_decode_wire(const sonicell_mfx_param_info_t *info,int32_t wire_value,int32_t *value)
{
    int32_t semantic;
    const int16_t *choices;
    uint8_t count;
    if(!info||!value)return false;
    if(info->discrete_id){
        /* Roland stores selectable MFX values as zero-based choice indexes.
           The display/value table is one-based or contains physical values;
           convert the wire index through that table instead of displaying it. */
        if(!mfx_discrete_list(info->discrete_id,&choices,&count))return false;
        /* SonicCell discrete parameters use zero-based choice indexes.
           Reject values outside the documented choice range; never invent
           legacy aliases or accept display-table values as wire encodings. */
        if(wire_value<0 || wire_value>=count)return false;
        semantic=choices[wire_value];
    }else{
        /* Continuous parameter data is offset from that parameter's
           documented minimum. This applies to positive-minimum controls
           too (e.g. EQ Mid Freq: wire 16 means 216 Hz, not invalid 16 Hz). */
        semantic=wire_value+info->minimum;
    }
    if(!sonicell_mfx_param_value_valid(info,semantic))return false;
    *value=semantic;
    return true;
}
bool sonicell_mfx_param_encode_wire(const sonicell_mfx_param_info_t *info,int32_t value,int32_t *wire_value)
{
    int32_t encoded;
    const int16_t *choices;
    uint8_t count;
    if(!info||!wire_value||!sonicell_mfx_param_value_valid(info,value))return false;
    if(info->discrete_id){
        if(!mfx_discrete_list(info->discrete_id,&choices,&count))return false;
        for(unsigned i=0;i<count;i++)if(choices[i]==value){*wire_value=(int32_t)i;return true;}
        return false;
    }
    encoded=value-info->minimum;
    if(encoded<SONICELL_EFFECT_PARAM_MIN||encoded>SONICELL_EFFECT_PARAM_MAX)return false;
    *wire_value=encoded;
    return true;
}

bool sonicell_mfx_param_value_valid(const sonicell_mfx_param_info_t *info,int32_t raw)
{
    const int16_t *values;uint8_t count;
    if(!info)return false;
    /* Zero is BYPASS only for Hz parameters whose metadata explicitly has
       a zero minimum. Positive-minimum controls (e.g. EQ Mid Freq) must not
       accept or display zero as a synthetic bypass value. */
    if(info->unit==SONICELL_MFX_UNIT_HZ && info->minimum==0) {
        if(raw==0)return true;
        /* This SonicCell delay-frequency family has a 200 Hz active floor. */
        if(info->maximum==8000)return raw>=200&&raw<=8000;
    }
    if(info->discrete_id){
        if(!mfx_discrete_list(info->discrete_id,&values,&count))return false;
        for(unsigned i=0;i<count;i++)if(raw==values[i])return true;
        return false;
    }
    return raw>=info->minimum&&raw<=info->maximum;
}

static size_t mfx_append(char *out,size_t capacity,size_t used,const char *text)
{
    if(!out||!capacity||!text||used>=capacity)return used;
    while(*text&&used+1u<capacity)out[used++]=*text++;
    out[used]='\0';return used;
}
static size_t mfx_append_i32(char *out,size_t capacity,size_t used,int32_t value)
{
    char digits[12];unsigned n=0;uint32_t magnitude;
    if(value<0){used=mfx_append(out,capacity,used,"-");magnitude=(uint32_t)(-(int64_t)value);}
    else magnitude=(uint32_t)value;
    do{digits[n++]=(char)('0'+magnitude%10u);magnitude/=10u;}while(magnitude&&n<sizeof digits);
    while(n&&used+1u<capacity)out[used++]=digits[--n];
    if(capacity)out[used<capacity?used:capacity-1u]='\0';
    return used;
}
bool sonicell_mfx_param_format(const sonicell_mfx_param_info_t *info,int32_t raw,char *out,size_t capacity)
{
    const int16_t *values;uint8_t count;size_t used=0;
    static const char *const units[]={"","dB","Hz","ms","deg","%","",""};
    if(!info||!out||!capacity)return false;
    out[0]='\0';
    if(info->discrete_id==DISC_EQ_MID_FREQ){
        if(!mfx_discrete_list(info->discrete_id,&values,&count))return false;
        for(unsigned i=0;i<count;i++)if(raw==values[i]){
            if(raw>=1000){
                /* Display 1 kHz and above in kHz, rounded to one decimal:
                   1250 Hz -> 1.3 kHz, 3150 Hz -> 3.2 kHz. */
                int32_t tenths=(raw+50)/100;
                used=mfx_append_i32(out,capacity,used,tenths/10);
                used=mfx_append(out,capacity,used,".");
                used=mfx_append_i32(out,capacity,used,tenths%10);
                (void)mfx_append(out,capacity,used," kHz");
            }else{
                used=mfx_append_i32(out,capacity,used,raw);
                (void)mfx_append(out,capacity,used," Hz");
            }
            return true;
        }
        (void)mfx_append(out,capacity,used,"?");return true;
    }
    if(info->discrete_id){
        if(!mfx_discrete_list(info->discrete_id,&values,&count)){mfx_append(out,capacity,used,"?");return true;}
        for(unsigned i=0;i<count;i++)if(raw==values[i]){
            uint16_t offset=mfx_discrete_label_offset(info->discrete_id,i);
            if(offset==UINT16_MAX||!memchr(&mfx_label_pool[offset],'\0',sizeof mfx_label_pool-offset)){
                mfx_append(out,capacity,used,"?");return false;
            }
            mfx_append(out,capacity,used,&mfx_label_pool[offset]);return true;
        }
        mfx_append(out,capacity,used,"?");return true;
    }
    if(!sonicell_mfx_param_value_valid(info,raw)){mfx_append(out,capacity,used,"?");return true;}
    if(info->unit==SONICELL_MFX_UNIT_HZ && info->minimum==0 && raw==0){
        (void)mfx_append(out,capacity,used,"BYPASS");return true;
    }
    if(info->unit==SONICELL_MFX_UNIT_BALANCE){
        used=mfx_append(out,capacity,used,"D");
        used=mfx_append_i32(out,capacity,used,100-raw);
        used=mfx_append(out,capacity,used,":");
        used=mfx_append_i32(out,capacity,used,raw);
        (void)mfx_append(out,capacity,used,"W");
        return true;
    }
    if(info->unit==SONICELL_MFX_UNIT_PAN){
        if(raw<0){used=mfx_append(out,capacity,used,"L");(void)mfx_append_i32(out,capacity,used,-raw);}
        else if(raw>0){used=mfx_append_i32(out,capacity,used,raw);(void)mfx_append(out,capacity,used,"R");}
        else (void)mfx_append(out,capacity,used,"0");
        return true;
    }
    if(info->unit==SONICELL_MFX_UNIT_DB&&raw>0)used=mfx_append(out,capacity,used,"+");
    if(info->scale>1){
        int32_t whole=raw/info->scale,fraction=raw%info->scale;
        if(fraction<0)fraction=-fraction;
        used=mfx_append_i32(out,capacity,used,whole);
        if(info->decimals){
            used=mfx_append(out,capacity,used,".");
            int32_t divisor=info->scale/10;
            for(unsigned i=0;i<info->decimals;i++){
                int32_t digit=divisor>0?fraction/divisor:0;
                char d[2]={(char)('0'+(digit%10)),0};
                used=mfx_append(out,capacity,used,d);
                if(divisor>1)fraction%=divisor;
                divisor/=10;
            }
        }
    }else used=mfx_append_i32(out,capacity,used,raw);
    if(info->unit){
        used=mfx_append(out,capacity,used," ");
        (void)mfx_append(out,capacity,used,units[info->unit]);
    }
    return true;
}
int32_t sonicell_mfx_param_adjust(const sonicell_mfx_param_info_t *info,int32_t raw,int delta)
{
    const int16_t *values;uint8_t count;
    if(!info)return raw;
    if(info->discrete_id&&mfx_discrete_list(info->discrete_id,&values,&count)){
        unsigned index=0;for(unsigned i=0;i<count;i++)if(raw==values[i]){index=i;break;}
        int next=(int)index+delta;if(next<0)next=0;if(next>=(int)count)next=(int)count-1;return values[next];
    }
    int64_t next=(int64_t)raw+(int64_t)delta*(info->step>0?info->step:1);
    if(next<info->minimum)next=info->minimum;
    if(next>info->maximum)next=info->maximum;
    return (int32_t)next;
}


void sonicell_mfx_param_label_compact(const char *source,char out[6])
{
    static const struct { const char *from; const char *to; } abbreviations[] = {
        {"Frequency","Freq"},{"Sensitivity","Sens"},{"Resonance","Res"},
        {"Modulation","Mod"},{"Acceleration","Accel"},{"Feedback","Fbk"},
        {"Balance","Bal"},{"Threshold","Thrs"},{"Parameter","Param"},
        {"Velocity","Vel"},{"Position","Pos"},{"Preamp","Pre"},
        {"Delay","Dly"},{"Level","Lvl"},{"Depth","Dpth"},
        {"Width","Wdth"},{"Phase","Phas"}
    };
    char expanded[48];size_t n=0u;
    if(!out)return;
    out[0]='\0';
    if(!source)return;
    /* Preserve the distinguishing suffixes of the eleven EQ controls. */
    static const struct { const char *from; const char *to; } eq_labels[] = {
        {"Low Freq","LoFq"},{"Low Gain","LoGn"},
        {"Mid1 Freq","M1Fq"},{"Mid1 Gain","M1Gn"},{"Mid1 Q","M1Q"},
        {"Mid2 Freq","M2Fq"},{"Mid2 Gain","M2Gn"},{"Mid2 Q","M2Q"},
        {"High Freq","HiFq"},{"High Gain","HiGn"},{"Level","Level"}
    };
    for(unsigned i=0;i<sizeof eq_labels/sizeof eq_labels[0];++i){
        if(strcmp(source,eq_labels[i].from)==0){
            memcpy(out,eq_labels[i].to,strlen(eq_labels[i].to)+1u);
            return;
        }
    }
    while(*source&&n+1u<sizeof expanded)expanded[n++]=*source++;
    expanded[n]='\0';
    for(unsigned a=0;a<sizeof abbreviations/sizeof abbreviations[0];++a){
        char *at=strstr(expanded,abbreviations[a].from);
        if(at){
            char temp[48];size_t prefix=(size_t)(at-expanded);
            size_t old_len=strlen(abbreviations[a].from),new_len=strlen(abbreviations[a].to);
            size_t suffix=strlen(at+old_len);
            memcpy(temp,expanded,prefix);
            memcpy(temp+prefix,abbreviations[a].to,new_len);
            memcpy(temp+prefix+new_len,at+old_len,suffix+1u);
            memcpy(expanded,temp,sizeof expanded);
        }
    }
    size_t i=0u;while(i<5u&&expanded[i]){out[i]=expanded[i];++i;}
    while(i&&out[i-1u]==' ')--i;
    out[i]='\0';
}
