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
 uint8_t address[4],size[4]={0,0,0,1};unsigned sum=0;
 if(!out||capacity<SONICELL_EFFECT_PARAM_REQUEST_MAX||device_id>0x7fu||!sonicell_mfx_output_address(section,parameter,address))return 0u;
 out[0]=0xf0;out[1]=0x41;out[2]=device_id;out[3]=0;out[4]=0;out[5]=0x25;out[6]=0x11;
 for(unsigned i=0;i<4u;i++){out[7+i]=address[i];sum+=address[i];}
 for(unsigned i=0;i<4u;i++){out[11+i]=size[i];sum+=size[i];}
 out[15]=(uint8_t)((128u-(sum&0x7fu))&0x7fu);out[16]=0xf7;return SONICELL_EFFECT_PARAM_REQUEST_MAX;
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
    DISC_REVERB_TYPE, DISC_GATED_REVERB_TYPE, DISC_AUTO_WAH_FILTER
};
/* SonicCell SysEx uses one-based enum indexes for these selectable values. */
static const int16_t d_eq_low_freq[]={1,2};

static const int16_t d_q[]={5,10,20,40,80};

static const int16_t d_eq_high_freq[]={1,2,3};

static const int16_t d_filter_type[]={0,1,2,3};

static const int16_t d_filter_slope[]={-12,-24,-36};

static const int16_t d_on_off[]={0,1};

static const int16_t d_wave[]={0,1,2,3,4};

static const int16_t d_low_boost_width[]={0,1,2};

static const int16_t d_simple_filter[]={0,1,2};
static const int16_t d_auto_wah_filter[]={0,1};

static const int16_t d_polarity[]={0,1};

static const int16_t d_phaser_mode[]={0,1,2};

static const int16_t d_infinite_mode[]={1,2,3,4};

static const int16_t d_vowel[]={0,1,2,3,4};

static const int16_t d_speaker[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};

static const int16_t d_mic[]={1,2,3};

static const int16_t d_slow_fast[]={0,1};

static const int16_t d_inverse_synchro[]={0,1};

static const int16_t d_legato_slash[]={0,1};

static const int16_t d_output_mode[]={0,1};
static const int16_t d_amp_type[]={0,1,2,3};
static const int16_t d_preamp_type[]={0,1,2,3,4,5,6,7,8,9,10,11,12};
static const int16_t d_preamp_gain[]={0,1,2};
static const int16_t d_ratio[]={0,1,2,3};
static const int16_t d_gate_mode[]={0,1};
static const int16_t d_phase[]={0,1};
static const int16_t d_feedback_mode[]={0,1};
static const int16_t d_num_note[]={0,1};
static const int16_t d_note_value[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21};
static const int16_t d_tape_mode[]={0,1,2,3,4,5,6};
static const int16_t d_wp_type[]={0,1};
static const int16_t d_disc_noise[]={0,1,2,3};
static const int16_t d_hum_freq[]={50,60};
static const int16_t d_disc_type[]={0,1,2};
static const int16_t d_reverb_type[]={0,1,2,3,4,5};
static const int16_t d_gated_reverb_type[]={0,1,2,3};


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
    "MIDDLE\0"
    "HIGH\0"
    "1.5:1\0"
    "2:1\0"
    "4:1\0"
    "100:1\0"
    "GATE\0"
    "DUCK\0"
    "MSEC\0"
    "NOTE\0"
    "NORMAL\0"
    "CROSS\0"
    "1/64T\0"
    "1/64\0"
    "1/32T\0"
    "1/32\0"
    "D1/32\0"
    "1/16T\0"
    "1/16\0"
    "D1/16\0"
    "1/8T\0"
    "1/8\0"
    "D1/8\0"
    "1/4T\0"
    "1/4\0"
    "D1/4\0"
    "1/2T\0"
    "1/2\0"
    "D1/2\0"
    "1/1T\0"
    "1/1\0"
    "D1/1\0"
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
;
static const uint16_t l_eq_low_freq[] = {0,7};
static const uint16_t l_q[] = {14,18,22,26,30};
static const uint16_t l_eq_high_freq[] = {34,40,46};
static const uint16_t l_filter_type[] = {52,56,60,64};
static const uint16_t l_filter_slope[] = {70,77,84};
static const uint16_t l_on_off[] = {91,95};
static const uint16_t l_wave[] = {98,102,106,110,115};
static const uint16_t l_low_boost_width[] = {120,125,129};
static const uint16_t l_simple_filter[] = {91,52,60};
static const uint16_t l_auto_wah_filter[] = {52,56};
static const uint16_t l_polarity[] = {136,139};
static const uint16_t l_phaser_mode[] = {144,152,160};
static const uint16_t l_infinite_mode[] = {169,171,173,175};
static const uint16_t l_vowel[] = {177,179,181,183,185};
static const uint16_t l_speaker[] = {187,195,203,210,217,225,233,241,249,257,262,267,272,277,283,291};
static const uint16_t l_mic[] = {169,171,173};
static const uint16_t l_slow_fast[] = {299,304};
static const uint16_t l_inverse_synchro[] = {309,317};
static const uint16_t l_legato_slash[] = {325,332};
static const uint16_t l_output_mode[] = {338,346};
static const uint16_t l_amp_type[] = {353,359,283,291};
static const uint16_t l_preamp_type[] = {210,368,379,391,399,407,416,426,437,448,453,464,475};
static const uint16_t l_preamp_gain[] = {480,484,491};
static const uint16_t l_ratio[] = {496,502,506,510};
static const uint16_t l_gate_mode[] = {516,521};
static const uint16_t l_phase[] = {536,267};
static const uint16_t l_feedback_mode[] = {536,543};
static const uint16_t l_num_note[] = {526,531};
static const uint16_t l_tape_mode[] = {659,661,663,665,669,673,677};
static const uint16_t l_wp_type[] = {683,689};
static const uint16_t l_disc_noise[] = {694,697,700,703};
static const uint16_t l_hum_freq[] = {707,713};
static const uint16_t l_disc_type[] = {694,697,700};
static const uint16_t l_reverb_type[] = {719,725,731,738,745,751};
static const uint16_t l_gated_reverb_type[] = {536,757,765,772};
static const uint16_t l_note_value[] = {549,555,560,566,571,577,583,588,594,599,603,608,613,617,622,627,631,636,641,645,650,655};

static bool mfx_discrete_list(uint8_t id,const int16_t **values,const uint16_t **labels,uint8_t *count)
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
    MFX_LIST(DISC_AUTO_WAH_FILTER,d_auto_wah_filter,l_auto_wah_filter);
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
    MFX_LIST(DISC_AMP_TYPE,d_amp_type,l_amp_type);
    MFX_LIST(DISC_PREAMP_TYPE,d_preamp_type,l_preamp_type);
    MFX_LIST(DISC_PREAMP_GAIN,d_preamp_gain,l_preamp_gain);
    MFX_LIST(DISC_RATIO,d_ratio,l_ratio);
    MFX_LIST(DISC_GATE_MODE,d_gate_mode,l_gate_mode);
    MFX_LIST(DISC_PHASE,d_phase,l_phase);
    MFX_LIST(DISC_FEEDBACK_MODE,d_feedback_mode,l_feedback_mode);
    MFX_LIST(DISC_NUM_NOTE,d_num_note,l_num_note);
    MFX_LIST(DISC_NOTE_VALUE,d_note_value,l_note_value);
    MFX_LIST(DISC_TAPE_MODE,d_tape_mode,l_tape_mode);
    MFX_LIST(DISC_WP_TYPE,d_wp_type,l_wp_type);
    MFX_LIST(DISC_DISC_NOISE,d_disc_noise,l_disc_noise);
    MFX_LIST(DISC_HUM_FREQ,d_hum_freq,l_hum_freq);
    MFX_LIST(DISC_DISC_TYPE,d_disc_type,l_disc_type);
    MFX_LIST(DISC_REVERB_TYPE,d_reverb_type,l_reverb_type);
    MFX_LIST(DISC_GATED_REVERB_TYPE,d_gated_reverb_type,l_gated_reverb_type);
    default:return false;
    }
#undef MFX_LIST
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
MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_HZ),
MFX_INFO(5,80,5,10,1,SONICELL_MFX_FMT_DECIMAL,SONICELL_MFX_UNIT_NONE),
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
MFX_INFO(1,4,1,1,0,SONICELL_MFX_FMT_INTEGER,SONICELL_MFX_UNIT_NONE),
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
static const uint8_t mfx_ids_packed[523] = {
129, 48, 8, 196, 32, 16, 133, 96, 8, 130, 32, 8, 130, 32, 16, 198,
113, 28, 136, 129, 24, 136, 97, 36, 202, 34, 8, 6, 211, 24, 134, 130,
56, 143, 97, 24, 134, 97, 24, 134, 97, 24, 134, 97, 24, 134, 97, 24,
134, 33, 8, 6, 100, 24, 70, 244, 24, 146, 32, 24, 136, 49, 77, 143,
129, 24, 148, 32, 84, 134, 117, 25, 134, 129, 25, 143, 145, 25, 154, 33,
8, 6, 102, 60, 70, 102, 104, 155, 33, 8, 6, 103, 60, 134, 97, 84,
130, 96, 116, 158, 97, 84, 130, 96, 24, 70, 36, 8, 159, 97, 24, 134,
97, 24, 134, 97, 24, 134, 97, 24, 134, 225, 60, 134, 32, 24, 206, 99,
8, 130, 81, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 101, 24,
134, 97, 24, 134, 97, 24, 134, 97, 24, 134, 1, 62, 79, 104, 60, 79,
104, 24, 6, 136, 60, 143, 97, 24, 207, 99, 24, 134, 40, 8, 6, 52,
140, 143, 33, 9, 194, 103, 64, 195, 248, 24, 146, 38, 8, 159, 1, 13,
227, 99, 72, 218, 38, 8, 159, 1, 13, 227, 99, 72, 218, 70, 10, 194,
103, 140, 143, 81, 154, 229, 103, 140, 143, 241, 24, 210, 103, 140, 143, 33,
9, 194, 103, 64, 195, 248, 24, 18, 41, 8, 159, 1, 13, 227, 99, 72,
26, 41, 8, 159, 49, 140, 143, 33, 141, 143, 33, 125, 198, 48, 62, 134,
164, 141, 143, 33, 105, 159, 49, 140, 143, 33, 105, 219, 248, 24, 146, 182,
125, 134, 113, 10, 66, 101, 24, 167, 32, 84, 134, 97, 32, 167, 32, 84,
134, 97, 32, 167, 32, 84, 6, 130, 26, 70, 106, 24, 134, 129, 32, 214,
101, 24, 149, 97, 168, 130, 96, 24, 198, 170, 10, 130, 97, 176, 134, 97,
124, 70, 219, 194, 112, 172, 189, 130, 240, 25, 46, 172, 189, 149, 32, 124,
134, 220, 206, 218, 43, 183, 179, 246, 86, 130, 240, 25, 114, 59, 203, 237,
28, 107, 175, 252, 204, 134, 36, 8, 174, 235, 106, 175, 97, 24, 130, 240,
25, 174, 235, 186, 218, 107, 24, 134, 33, 8, 159, 225, 186, 174, 171, 189,
85, 85, 85, 134, 97, 24, 130, 96, 180, 218, 91, 25, 109, 219, 106, 111,
85, 25, 134, 224, 82, 161, 246, 26, 134, 97, 8, 130, 235, 186, 218, 107,
24, 6, 41, 8, 159, 209, 134, 218, 91, 9, 194, 103, 184, 161, 246, 86,
130, 240, 25, 183, 97, 8, 66, 85, 85, 180, 97, 24, 134, 81, 67, 3,
254, 26, 249, 107, 232, 175, 33, 8, 159, 97, 215, 208, 32, 8, 159, 81,
67, 131, 97, 124, 70, 40, 124, 134, 97, 236, 134, 97, 24, 134, 97, 24,
159, 225, 255, 173, 38, 8, 159, 225, 255, 173, 86, 25, 254, 223, 106, 149,
33, 8, 159, 225, 251, 190, 239, 251, 190, 239, 251, 190, 239, 251, 190, 207,
143, 198, 43, 8, 159, 209, 143, 163, 32, 124, 6
};
static const uint8_t mfx_cnt_packed[42] = {
96, 41, 101, 22, 44, 171, 149, 197, 20, 58, 208, 24, 8, 23, 84, 139,
33, 132, 22, 107, 171, 61, 99, 16, 130, 230, 156, 149, 30, 100, 14, 194,
213, 82, 114, 16, 29, 210, 16, 132, 232, 0
};
static const uint8_t mfx_off_packed[84] = {
0, 0, 176, 64, 5, 31, 148, 0, 3, 16, 69, 64, 209, 133, 24, 109,
228, 49, 200, 34, 146, 136, 130, 138, 43, 190, 56, 147, 77, 58, 243, 248,
115, 209, 71, 39, 189, 164, 147, 66, 70, 69, 229, 85, 91, 115, 229, 21,
88, 98, 153, 125, 102, 90, 107, 184, 5, 7, 29, 120, 236, 233, 167, 160,
134, 37, 202, 184, 35, 145, 82, 138, 169, 102, 156, 117, 10, 170, 168, 166,
170, 202, 154, 43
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
    if(!i||!e||e>65||p>=mfx_count_at((uint8_t)e))return false;
    uint8_t n=mfx_id_at((uint16_t)(mfx_offset_at((uint8_t)e)+p));
    if(!n||n>=sizeof mfx_defs/sizeof mfx_defs[0])return false;
    *i=mfx_defs[n];
    /* Auto Wah exposes only LPF/BPF; the shared simple-filter enum used by
       chorus/flanger effects (OFF/LPF/HPF) is not valid for this parameter. */
    if(e==8u&&p==0u)i->discrete_id=DISC_AUTO_WAH_FILTER;
    if(e==65u&&p==2u){i->minimum=5;i->maximum=500;i->scale=1;i->decimals=0;}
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
    if(!info||!value)return false;
    semantic=wire_value;
    if(!info->discrete_id && info->minimum<0) semantic+=info->minimum;
    if(!sonicell_mfx_param_value_valid(info,semantic))return false;
    *value=semantic;
    return true;
}
bool sonicell_mfx_param_encode_wire(const sonicell_mfx_param_info_t *info,int32_t value,int32_t *wire_value)
{
    int32_t encoded;
    if(!info||!wire_value||!sonicell_mfx_param_value_valid(info,value))return false;
    encoded=value;
    if(!info->discrete_id && info->minimum<0) encoded-=info->minimum;
    if(encoded<SONICELL_EFFECT_PARAM_MIN||encoded>SONICELL_EFFECT_PARAM_MAX)return false;
    *wire_value=encoded;
    return true;
}

bool sonicell_mfx_param_value_valid(const sonicell_mfx_param_info_t *info,int32_t raw)
{
    const int16_t *values;const uint16_t *labels;uint8_t count;
    if(!info)return false;
    /* SonicCell frequency controls may use zero as BYPASS even when their
       documented audible range starts above zero. Otherwise validate against
       each effect's actual metadata instead of imposing a global 200 Hz floor. */
    if(info->unit==SONICELL_MFX_UNIT_HZ) {
        if (raw == 0) return true; /* SonicCell BYPASS */
        /* The 0..8000 Hz delay-frequency family has a 200 Hz minimum
           for active values; other Hz parameters use their own metadata. */
        if (info->minimum == 0 && info->maximum == 8000)
            return raw >= 200 && raw <= 8000;
        return raw >= info->minimum && raw <= info->maximum;
    }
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
    const int16_t *values;const uint16_t *labels;uint8_t count;size_t used=0;
    static const char *const units[]={"","dB","Hz","ms","deg","%","",""};
    if(!info||!out||!capacity)return false;
    out[0]='\0';
    if(info->discrete_id){
        if(!mfx_discrete_list(info->discrete_id,&values,&labels,&count)){mfx_append(out,capacity,used,"?");return true;}
        for(unsigned i=0;i<count;i++)if(raw==values[i]){mfx_append(out,capacity,used,&mfx_label_pool[labels[i]]);return true;}
        mfx_append(out,capacity,used,"?");return true;
    }
    if(!sonicell_mfx_param_value_valid(info,raw)){mfx_append(out,capacity,used,"?");return true;}
    if(info->unit==SONICELL_MFX_UNIT_HZ && raw==0){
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
    const int16_t *values;const uint16_t *labels;uint8_t count;
    if(!info)return raw;
    if(info->unit==SONICELL_MFX_UNIT_HZ && info->minimum==0 && info->maximum==8000){
        if(raw==0){if(delta<=0)return 0;int64_t first=200+(int64_t)(delta-1)*(info->step>0?info->step:1);return first>8000?8000:(int32_t)first;}
        int64_t next=(int64_t)raw+(int64_t)delta*(info->step>0?info->step:1);
        if (next < 200) return 0;
        if (next > 8000) next = 8000;
        return (int32_t)next;
    }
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
    const int16_t *values;const uint16_t *labels;uint8_t count;
    if(!info)return 0;
    if(info->unit==SONICELL_MFX_UNIT_HZ && info->minimum==0 && info->maximum==8000){
        if (raw <= 0) return 0;
        if (raw < 200) raw = 200;
        if (raw > 8000) raw = 8000;
        return (int)(((int64_t)(raw-200)*100+3900)/7800);
    }
    if(info->discrete_id&&mfx_discrete_list(info->discrete_id,&values,&labels,&count)){
        for(unsigned i=0;i<count;i++)if(raw==values[i])return count<=1u?0:(int)((i*100u+(count-1u)/2u)/(count-1u));
        return 0;
    }
    if(info->maximum<=info->minimum)return 0;
    if(raw<info->minimum)raw=info->minimum;
    if(raw>info->maximum)raw=info->maximum;
    return (int)(((int64_t)(raw-info->minimum)*100+(info->maximum-info->minimum)/2)/(info->maximum-info->minimum));
}
