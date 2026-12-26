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
    uint8_t size[4]={0,0,0,1}; unsigned sum=0;
    if(!out || capacity<SONICELL_EFFECT_PARAM_REQUEST_MAX || device_id>0x7f || section>=SONICELL_SECTION_COUNT)return 0u;
    out[0]=0xf0;out[1]=0x41;out[2]=device_id;out[3]=0;out[4]=0;out[5]=0x25;out[6]=0x11;
    for(unsigned i=0;i<4u;i++){out[7+i]=addresses[section][i];sum+=addresses[section][i];}
    for(unsigned i=0;i<4u;i++){out[11+i]=size[i];sum+=size[i];}
    out[15]=(uint8_t)((128u-(sum&0x7f))&0x7f);out[16]=0xf7;
    return SONICELL_EFFECT_PARAM_REQUEST_MAX;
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
    if (!address || section >= SONICELL_SECTION_COUNT || parameter >= SONICELL_EFFECT_PARAM_COUNT) return false;
    unsigned offset = (section == SONICELL_SECTION_CHORUS ? 0x04u : 0x11u) + parameter * 4u;
    address[0]=bases[section][0]; address[1]=bases[section][1]; address[2]=bases[section][2]; address[3]=(uint8_t)offset;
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
    uint8_t address[4], size[4]={0,0,0,4};
    unsigned sum=0;
    if(!out || capacity<SONICELL_EFFECT_PARAM_REQUEST_MAX || device_id>0x7f ||
       !sonicell_effect_param_address(section,parameter,address)) return 0u;
    out[0]=0xf0; out[1]=0x41; out[2]=device_id; out[3]=0; out[4]=0; out[5]=0x25; out[6]=0x11;
    for(unsigned i=0;i<4u;i++){out[7+i]=address[i];sum+=address[i];}
    for(unsigned i=0;i<4u;i++){out[11+i]=size[i];sum+=size[i];}
    out[15]=(uint8_t)((128u-(sum&0x7f))&0x7f); out[16]=0xf7;
    return SONICELL_EFFECT_PARAM_REQUEST_MAX;
}

bool sonicell_effect_param_response_parse(const uint8_t *message,size_t length,unsigned *section,unsigned *parameter,int32_t *value)
{
    if(!message || !section || !parameter || !value || length!=17u ||
       message[0]!=0xf0 || message[1]!=0x41 || message[5]!=0x25 || message[6]!=0x12 || message[16]!=0xf7) return false;
    for(unsigned s=0;s<SONICELL_SECTION_COUNT;s++) for(unsigned p=0;p<SONICELL_EFFECT_PARAM_COUNT;p++) {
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


/* Compact Roland SonicCell MFX metadata.
   Numeric values use the manual's native units; discrete choices share lists. */
enum {
    DISC_EQ_LOW_FREQ=1, DISC_EQ_Q, DISC_EQ_HIGH_FREQ, DISC_FILTER_TYPE,
    DISC_FILTER_SLOPE, DISC_ON_OFF, DISC_WAVE, DISC_LOW_BOOST_WIDTH,
    DISC_SIMPLE_FILTER, DISC_POLARITY, DISC_PHASER_MODE, DISC_INFINITE_MODE,
    DISC_VOWEL, DISC_SPEAKER, DISC_MIC, DISC_SLOW_FAST, DISC_INVERSE_SYNCHRO,
    DISC_LEGATO_SLASH, DISC_OUTPUT_MODE
};
static const int16_t d_eq_low_freq[]={200,400};
static const char *const l_eq_low_freq[]={"200 Hz","400 Hz"};
static const int16_t d_q[]={5,10,20,40,80};
static const char *const l_q[]={"0.5","1.0","2.0","4.0","8.0"};
static const int16_t d_eq_high_freq[]={2000,4000,8000};
static const char *const l_eq_high_freq[]={"2 kHz","4 kHz","8 kHz"};
static const int16_t d_filter_type[]={0,1,2,3};
static const char *const l_filter_type[]={"LPF","BPF","HPF","NOTCH"};
static const int16_t d_filter_slope[]={-12,-24,-36};
static const char *const l_filter_slope[]={"-12 dB","-24 dB","-36 dB"};
static const int16_t d_on_off[]={0,1};
static const char *const l_on_off[]={"OFF","ON"};
static const int16_t d_wave[]={0,1,2,3,4};
static const char *const l_wave[]={"TRI","SQR","SIN","SAW1","SAW2"};
static const int16_t d_low_boost_width[]={0,1,2};
static const char *const l_low_boost_width[]={"WIDE","MID","NARROW"};
static const int16_t d_simple_filter[]={0,1,2};
static const char *const l_simple_filter[]={"OFF","LPF","HPF"};
static const int16_t d_polarity[]={0,1};
static const char *const l_polarity[]={"UP","DOWN"};
static const int16_t d_phaser_mode[]={0,1,2};
static const char *const l_phaser_mode[]={"4-STAGE","8-STAGE","12-STAGE"};
static const int16_t d_infinite_mode[]={1,2,3,4};
static const char *const l_infinite_mode[]={"1","2","3","4"};
static const int16_t d_vowel[]={0,1,2,3,4};
static const char *const l_vowel[]={"a","e","i","o","u"};
static const int16_t d_speaker[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
static const char *const l_speaker[]={"SMALL 1","SMALL 2","MIDDLE","JC-120","BUILT 1","BUILT 2","BUILT 3","BUILT 4","BUILT 5","BG 1","BG 2","MS 1","MS 2","METAL","2-STACK","3-STACK"};
static const int16_t d_mic[]={1,2,3};
static const char *const l_mic[]={"1","2","3"};
static const int16_t d_slow_fast[]={0,1};
static const char *const l_slow_fast[]={"SLOW","FAST"};
static const int16_t d_inverse_synchro[]={0,1};
static const char *const l_inverse_synchro[]={"INVERSE","SYNCHRO"};
static const int16_t d_legato_slash[]={0,1};
static const char *const l_legato_slash[]={"LEGATO","SLASH"};
static const int16_t d_output_mode[]={0,1};
static const char *const l_output_mode[]={"SPEAKER","PHONES"};

static bool mfx_discrete_list(uint8_t id,const int16_t **values,const char *const **labels,uint8_t *count)
{
#define MFX_LIST(n,v,l) case n:*values=v;*labels=l;*count=(uint8_t)(sizeof(v)/sizeof((v)[0]));return true
    if(!values||!labels||!count)return false;
    switch(id){
    MFX_LIST(DISC_EQ_LOW_FREQ,d_eq_low_freq,l_eq_low_freq);
    MFX_LIST(DISC_EQ_Q,d_q,l_q);
    MFX_LIST(DISC_EQ_HIGH_FREQ,d_eq_high_freq,l_eq_high_freq);
    MFX_LIST(DISC_FILTER_TYPE,d_filter_type,l_filter_type);
    MFX_LIST(DISC_FILTER_SLOPE,d_filter_slope,l_filter_slope);
    MFX_LIST(DISC_ON_OFF,d_on_off,l_on_off);
    MFX_LIST(DISC_WAVE,d_wave,l_wave);
    MFX_LIST(DISC_LOW_BOOST_WIDTH,d_low_boost_width,l_low_boost_width);
    MFX_LIST(DISC_SIMPLE_FILTER,d_simple_filter,l_simple_filter);
    MFX_LIST(DISC_POLARITY,d_polarity,l_polarity);
    MFX_LIST(DISC_PHASER_MODE,d_phaser_mode,l_phaser_mode);
    MFX_LIST(DISC_INFINITE_MODE,d_infinite_mode,l_infinite_mode);
    MFX_LIST(DISC_VOWEL,d_vowel,l_vowel);
    MFX_LIST(DISC_SPEAKER,d_speaker,l_speaker);
    MFX_LIST(DISC_MIC,d_mic,l_mic);
    MFX_LIST(DISC_SLOW_FAST,d_slow_fast,l_slow_fast);
    MFX_LIST(DISC_INVERSE_SYNCHRO,d_inverse_synchro,l_inverse_synchro);
    MFX_LIST(DISC_LEGATO_SLASH,d_legato_slash,l_legato_slash);
    MFX_LIST(DISC_OUTPUT_MODE,d_output_mode,l_output_mode);
    default:return false;
    }
#undef MFX_LIST
}
#define MFX_INFO(lo,hi,st,sc,dp,fmt,u) {(int16_t)(lo),(int16_t)(hi),(int16_t)(st),(uint16_t)(sc),(uint8_t)(dp),(uint8_t)(fmt),(uint8_t)(u),0}
#define MFX_ENUM(id) {0,0,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE,(uint8_t)(id)}
#define MI MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE)
#define DB15 MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB)
#define RATE10 MFX_INFO(5,1000,1,100,2,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_HZ)
#define MS100 MFX_INFO(0,1000,1,10,1,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_MS)

static const sonicell_mfx_param_info_t mfx_eq_info[11]={
 MFX_ENUM(DISC_EQ_LOW_FREQ),DB15,MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),DB15,
 MFX_INFO(5,80,5,10,1,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_NONE),
 MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),DB15,
 MFX_INFO(5,80,5,10,1,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_NONE),
 MFX_ENUM(DISC_EQ_HIGH_FREQ),DB15,MI
};
static const sonicell_mfx_param_info_t mfx_spectrum_info[10]={
 DB15,DB15,DB15,DB15,DB15,DB15,DB15,DB15,
 MFX_INFO(5,80,5,10,1,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_NONE),MI
};
static const sonicell_mfx_param_info_t mfx_isolator_info[10]={
 MFX_INFO(-60,4,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
 MFX_INFO(-60,4,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
 MFX_INFO(-60,4,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
 MFX_ENUM(DISC_ON_OFF),MI,MFX_ENUM(DISC_ON_OFF),MI,MFX_ENUM(DISC_ON_OFF),MI,MI
};
static const sonicell_mfx_param_info_t mfx_low_boost_info[6]={
 MFX_INFO(50,125,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
 MFX_INFO(0,12,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
 MFX_ENUM(DISC_LOW_BOOST_WIDTH),DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_super_filter_info[11]={
 MFX_ENUM(DISC_FILTER_TYPE),MFX_ENUM(DISC_FILTER_SLOPE),MI,MI,
 MFX_INFO(0,12,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DB),
 MFX_ENUM(DISC_ON_OFF),MFX_ENUM(DISC_WAVE),RATE10,MI,MI,MI
};
static const sonicell_mfx_param_info_t mfx_step_filter_info[16]={
 MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI
};
static const sonicell_mfx_param_info_t mfx_enhancer_info[5]={MI,MI,DB15,DB15,MI};
static const sonicell_mfx_param_info_t mfx_auto_wah_info[11]={
 MFX_ENUM(DISC_SIMPLE_FILTER),MI,MI,MI,MFX_ENUM(DISC_POLARITY),RATE10,MI,
 MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DEG),DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_humanizer_info[13]={
 MFX_ENUM(DISC_ON_OFF),MI,MFX_ENUM(DISC_VOWEL),MFX_ENUM(DISC_VOWEL),RATE10,MI,
 MFX_ENUM(DISC_ON_OFF),MI,MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
 DB15,DB15,MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),MI
};
static const sonicell_mfx_param_info_t mfx_speaker_info[5]={
 MFX_ENUM(DISC_SPEAKER),MFX_ENUM(DISC_MIC),MI,MI,MI
};
static const sonicell_mfx_param_info_t mfx_phaser_info[11]={
 MFX_ENUM(DISC_PHASER_MODE),MI,RATE10,MI,MFX_ENUM(DISC_INVERSE_SYNCHRO),MI,
 MFX_INFO(-98,98,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PERCENT),
 MI,DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_step_phaser_info[12]={
 MFX_ENUM(DISC_PHASER_MODE),MI,RATE10,MI,MFX_ENUM(DISC_INVERSE_SYNCHRO),MI,
 MFX_INFO(-98,98,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PERCENT),
 MFX_INFO(10,2000,1,100,2,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_HZ),MI,DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_multi_phaser_info[10]={
 MFX_INFO(1,4,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),MI,RATE10,MI,MI,MI,
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_infinite_phaser_info[8]={
 MFX_ENUM(DISC_INFINITE_MODE),MFX_INFO(-100,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
 MI,MI,MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_ring_mod_info[7]={
 MI,MI,MFX_ENUM(DISC_POLARITY),DB15,DB15,
 MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_BALANCE),MI
};
static const sonicell_mfx_param_info_t mfx_step_ring_mod_info[16]={
 MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI
};
static const sonicell_mfx_param_info_t mfx_tremolo_info[6]={
 MFX_ENUM(DISC_WAVE),RATE10,MI,DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_auto_pan_info[6]={
 MFX_ENUM(DISC_WAVE),RATE10,MI,DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_step_pan_info[16]={
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN),
 MFX_INFO(-64,63,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PAN)
};
static const sonicell_mfx_param_info_t mfx_slicer_info[16]={
 MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI,MI
};
static const sonicell_mfx_param_info_t mfx_rotary_info[11]={
 MFX_ENUM(DISC_SLOW_FAST),RATE10,RATE10, MFX_INFO(0,15,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
 MI,RATE10,RATE10,MFX_INFO(0,15,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),MI,MI,MI
};
static const sonicell_mfx_param_info_t mfx_vk_rotary_info[16]={
 MFX_ENUM(DISC_SLOW_FAST),MFX_ENUM(DISC_ON_OFF),RATE10,RATE10,MI,MI,MI,RATE10,RATE10,MI,MI,MI,
 MFX_INFO(0,10,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),DB15,DB15,MI
};
static const sonicell_mfx_param_info_t mfx_chorus_info[10]={
 MFX_ENUM(DISC_SIMPLE_FILTER),MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
 MS100,RATE10,MI,MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DEG),
 DB15,DB15,MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_BALANCE),MI
};
static const sonicell_mfx_param_info_t mfx_flanger_info[11]={
 MFX_ENUM(DISC_SIMPLE_FILTER),MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
 MS100,RATE10,MI,MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DEG),
 MFX_INFO(-98,98,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PERCENT),DB15,DB15,
 MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_BALANCE),MI
};
static const sonicell_mfx_param_info_t mfx_step_flanger_info[12]={
 MFX_ENUM(DISC_SIMPLE_FILTER),MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
 MS100,RATE10,MI,MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DEG),
 MFX_INFO(-98,98,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PERCENT),
 MFX_INFO(10,2000,1,100,2,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_HZ),
 DB15,DB15,MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_BALANCE),MI
};
static const sonicell_mfx_param_info_t mfx_3d_step_flanger_info[13]={
 MFX_ENUM(DISC_SIMPLE_FILTER),MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
 MS100,RATE10,MI,MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_DEG),
 MFX_INFO(-98,98,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_PERCENT),
 MFX_INFO(10,2000,1,100,2,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_HZ),
 MFX_ENUM(DISC_OUTPUT_MODE),DB15,DB15,MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_BALANCE),MI
};
#undef MFX_INFO
#undef MFX_ENUM
#undef MI
#undef DB15
#undef RATE10
#undef MS100

bool sonicell_mfx_param_info(unsigned effect_type,unsigned parameter,sonicell_mfx_param_info_t *info)
{
    const sonicell_mfx_param_info_t *table=NULL;unsigned count=0;
    if(!info||effect_type>SONICELL_MFX_TYPE_MAX||parameter>=SONICELL_EFFECT_PARAM_COUNT)return false;
    switch(effect_type){
    case 1:table=mfx_eq_info;count=11;break; case 2:table=mfx_spectrum_info;count=10;break;
    case 3:table=mfx_isolator_info;count=10;break; case 4:table=mfx_low_boost_info;count=6;break;
    case 5:table=mfx_super_filter_info;count=11;break; case 6:table=mfx_step_filter_info;count=16;break;
    case 7:table=mfx_enhancer_info;count=5;break; case 8:table=mfx_auto_wah_info;count=11;break;
    case 9:table=mfx_humanizer_info;count=13;break; case 10:table=mfx_speaker_info;count=5;break;
    case 11:table=mfx_phaser_info;count=11;break; case 12:table=mfx_step_phaser_info;count=12;break;
    case 13:table=mfx_multi_phaser_info;count=10;break; case 14:table=mfx_infinite_phaser_info;count=8;break;
    case 15:table=mfx_ring_mod_info;count=7;break; case 16:table=mfx_step_ring_mod_info;count=16;break;
    case 17:table=mfx_tremolo_info;count=6;break; case 18:table=mfx_auto_pan_info;count=6;break;
    case 19:table=mfx_step_pan_info;count=16;break; case 20:table=mfx_slicer_info;count=16;break;
    case 21:table=mfx_rotary_info;count=11;break; case 22:table=mfx_vk_rotary_info;count=16;break;
    case 23:table=mfx_chorus_info;count=10;break; case 24:table=mfx_flanger_info;count=11;break;
    case 25:table=mfx_step_flanger_info;count=12;break;
    case 31:table=mfx_3d_step_flanger_info;count=13;break;
    default:return false;
    }
    if(parameter>=count)return false;
    *info=table[parameter];return true;
}

bool sonicell_mfx_param_value_valid(const sonicell_mfx_param_info_t *info,int32_t raw)
{
    const int16_t *values;const char *const *labels;uint8_t count;
    if(!info)return false;
    if(info->discrete_id){
        if(!mfx_discrete_list(info->discrete_id,&values,&labels,&count))return false;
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
    const int16_t *values;const char *const *labels;uint8_t count;size_t used=0;
    static const char *const units[]={"","dB","Hz","ms","deg","%","",""};
    if(!info||!out||!capacity)return false;
    out[0]='\\0';
    if(info->discrete_id){
        if(!mfx_discrete_list(info->discrete_id,&values,&labels,&count)){mfx_append(out,capacity,used,"?");return true;}
        for(unsigned i=0;i<count;i++)if(raw==values[i]){mfx_append(out,capacity,used,labels[i]);return true;}
        mfx_append(out,capacity,used,"?");return true;
    }
    if(!sonicell_mfx_param_value_valid(info,raw)){mfx_append(out,capacity,used,"?");return true;}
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
    if(info->unit&&info->unit<sizeof units/sizeof units[0]){
        used=mfx_append(out,capacity,used," ");
        (void)mfx_append(out,capacity,used,units[info->unit]);
    }
    return true;
}
int32_t sonicell_mfx_param_adjust(const sonicell_mfx_param_info_t *info,int32_t raw,int delta)
{
    const int16_t *values;const char *const *labels;uint8_t count;
    if(!info)return raw;
    if(info->discrete_id&&mfx_discrete_list(info->discrete_id,&values,&labels,&count)){
        unsigned index=0;for(unsigned i=0;i<count;i++)if(raw==values[i]){index=i;break;}
        int next=(int)index+delta;if(next<0)next=0;if(next>=(int)count)next=(int)count-1;return values[next];
    }
    int64_t next=(int64_t)raw+(int64_t)delta*(info->step>0?info->step:1);
    if(next<info->minimum)next=info->minimum;
    if(next>info->maximum)next=info->maximum;
    return (int32_t)next;
}
int sonicell_mfx_param_percent(const sonicell_mfx_param_info_t *info,int32_t raw)
{
    const int16_t *values;const char *const *labels;uint8_t count;
    if(!info)return 0;
    if(info->discrete_id&&mfx_discrete_list(info->discrete_id,&values,&labels,&count)){
        for(unsigned i=0;i<count;i++)if(raw==values[i])return count<=1u?0:(int)((i*100u+(count-1u)/2u)/(count-1u));
        return 0;
    }
    if(info->maximum<=info->minimum)return 0;
    if(raw<info->minimum)raw=info->minimum;
    if(raw>info->maximum)raw=info->maximum;
    return (int)(((int64_t)(raw-info->minimum)*100+(info->maximum-info->minimum)/2)/(info->maximum-info->minimum));
}
