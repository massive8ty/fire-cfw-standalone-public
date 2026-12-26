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


/* Roland SonicCell parameter presentation metadata.
   Effect numbers are the Owner's Manual MFX numbers (01-65); parameter
   indexes follow the manual order used by the Fire's parameter catalogue. */
static const int16_t eq_low_freq_values[] = {200, 400};
static const char *const eq_low_freq_labels[] = {"200 Hz", "400 Hz"};
static const int16_t eq_q_values[] = {5, 10, 20, 40, 80};
static const char *const eq_q_labels[] = {"0.5", "1.0", "2.0", "4.0", "8.0"};
static const int16_t eq_high_freq_values[] = {2000, 4000, 8000};
static const char *const eq_high_freq_labels[] = {"2 kHz", "4 kHz", "8 kHz"};
static const int16_t filter_type_values[] = {0, 1, 2, 3};
static const char *const filter_type_labels[] = {"LPF", "BPF", "HPF", "NOTCH"};
static const int16_t filter_slope_values[] = {-12, -24, -36};
static const char *const filter_slope_labels[] = {"-12 dB", "-24 dB", "-36 dB"};
static const int16_t on_off_values[] = {0, 1};
static const char *const on_off_labels[] = {"OFF", "ON"};
static const int16_t wave_values[] = {0, 1, 2, 3, 4};
static const char *const wave_labels[] = {"TRI", "SQR", "SIN", "SAW1", "SAW2"};
static const int16_t low_boost_freq_values[] = {50, 56, 63, 71, 80, 90, 100, 112, 125};
static const char *const low_boost_freq_labels[] = {"50 Hz", "56 Hz", "63 Hz", "71 Hz", "80 Hz", "90 Hz", "100 Hz", "112 Hz", "125 Hz"};
static const int16_t low_boost_width_values[] = {0, 1, 2};
static const char *const low_boost_width_labels[] = {"WIDE", "MID", "NARROW"};
static const int16_t filter_type_simple_values[] = {0, 1, 2};
static const char *const filter_type_simple_labels[] = {"OFF", "LPF", "HPF"};

#define MFX_INFO(lo,hi,st,sc,dp,fmt,u) {lo,hi,st,sc,dp,fmt,u,NULL,NULL,0}
#define MFX_ENUM(vals,labs,n) {0,(int32_t)((n)-1),1,1,0,SONICELL_MFX_FMT_INTEGER,"",vals,labs,(uint8_t)(n)}
static const sonicell_mfx_param_info_t mfx_eq_info[11] = {
    MFX_ENUM(eq_low_freq_values,eq_low_freq_labels,2),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_UNIT,"Hz"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    {5,80,5,10,1,SONICELL_MFX_FMT_DECIMAL,"",eq_q_values,eq_q_labels,5},
    MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_UNIT,"Hz"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    {5,80,5,10,1,SONICELL_MFX_FMT_DECIMAL,"",eq_q_values,eq_q_labels,5},
    MFX_ENUM(eq_high_freq_values,eq_high_freq_labels,3),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,"")
};
static const sonicell_mfx_param_info_t mfx_spectrum_info[10] = {
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"), MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"), MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"), MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"), MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    {5,80,5,10,1,SONICELL_MFX_FMT_DECIMAL,"",eq_q_values,eq_q_labels,5},
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,"")
};
static const sonicell_mfx_param_info_t mfx_low_boost_info[6] = {
    MFX_ENUM(low_boost_freq_values,low_boost_freq_labels,9),
    MFX_INFO(0,12,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_ENUM(low_boost_width_values,low_boost_width_labels,3),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,"")
};
static const sonicell_mfx_param_info_t mfx_super_filter_info[11] = {
    MFX_ENUM(filter_type_values,filter_type_labels,4),
    MFX_ENUM(filter_slope_values,filter_slope_labels,3),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,12,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_ENUM(on_off_values,on_off_labels,2),
    MFX_ENUM(wave_values,wave_labels,5),
    MFX_INFO(5,1000,5,100,2,SONICELL_MFX_FMT_UNIT,"Hz"),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,"")
};
static const sonicell_mfx_param_info_t mfx_step_filter_info[16] = {
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""), MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,"")
};
static const sonicell_mfx_param_info_t mfx_chorus_info[10] = {
    MFX_ENUM(filter_type_simple_values,filter_type_simple_labels,3),
    MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_UNIT,"Hz"),
    MFX_INFO(0,1000,1,10,1,SONICELL_MFX_FMT_UNIT,"ms"),
    MFX_INFO(5,1000,1,100,2,SONICELL_MFX_FMT_UNIT,"Hz"),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_UNIT,"deg"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_UNIT,"%"),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,"")
};
static const sonicell_mfx_param_info_t mfx_flanger_info[11] = {
    MFX_ENUM(filter_type_simple_values,filter_type_simple_labels,3),
    MFX_INFO(200,8000,1,1,0,SONICELL_MFX_FMT_UNIT,"Hz"),
    MFX_INFO(0,1000,1,10,1,SONICELL_MFX_FMT_UNIT,"ms"),
    MFX_INFO(5,1000,1,100,2,SONICELL_MFX_FMT_UNIT,"Hz"),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,""),
    MFX_INFO(0,180,1,1,0,SONICELL_MFX_FMT_UNIT,"deg"),
    MFX_INFO(-98,98,1,1,0,SONICELL_MFX_FMT_UNIT,"%"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(-15,15,1,1,0,SONICELL_MFX_FMT_UNIT,"dB"),
    MFX_INFO(0,100,1,1,0,SONICELL_MFX_FMT_UNIT,"%"),
    MFX_INFO(0,127,1,1,0,SONICELL_MFX_FMT_INTEGER,"")
};
#undef MFX_INFO
#undef MFX_ENUM

bool sonicell_mfx_param_info(unsigned effect_type, unsigned parameter, sonicell_mfx_param_info_t *info)
{
    const sonicell_mfx_param_info_t *table = NULL;
    unsigned count = 0;
    if (!info || effect_type > SONICELL_MFX_TYPE_MAX || parameter >= SONICELL_EFFECT_PARAM_COUNT) return false;
    switch (effect_type) {
    case 1: table=mfx_eq_info; count=11; break;
    case 2: table=mfx_spectrum_info; count=10; break;
    case 4: table=mfx_low_boost_info; count=6; break;
    case 5: table=mfx_super_filter_info; count=11; break;
    case 6: table=mfx_step_filter_info; count=16; break;
    case 23: table=mfx_chorus_info; count=10; break;
    case 24: table=mfx_flanger_info; count=11; break;
    default: return false;
    }
    if (parameter >= count) return false;
    *info = table[parameter];
    return true;
}

static size_t mfx_append(char *out, size_t capacity, size_t used, const char *text)
{
    if (!out || !capacity || !text || used >= capacity) return used;
    while (*text && used + 1u < capacity) out[used++] = *text++;
    out[used] = '\\0';
    return used;
}

static size_t mfx_append_i32(char *out, size_t capacity, size_t used, int32_t value)
{
    char digits[12]; unsigned n=0; uint32_t magnitude;
    if (value < 0) { used=mfx_append(out,capacity,used,"-"); magnitude=(uint32_t)(-(int64_t)value); }
    else magnitude=(uint32_t)value;
    do { digits[n++]=(char)('0'+magnitude%10u); magnitude/=10u; } while(magnitude && n<sizeof digits);
    while(n && used+1u<capacity) out[used++]=digits[--n];
    if(capacity) out[used<capacity?used:capacity-1u]='\\0';
    return used;
}

bool sonicell_mfx_param_format(const sonicell_mfx_param_info_t *info, int32_t raw, char *out, size_t capacity)
{
    size_t used=0;
    if(!info || !out || !capacity) return false;
    out[0]='\\0';
    if(info->discrete_count) {
        for(unsigned i=0;i<info->discrete_count;i++) if(raw==info->discrete_values[i]) {
            mfx_append(out,capacity,used,info->discrete_labels[i]); return true;
        }
        mfx_append(out,capacity,used,"?");
        return true;
    }
    if(raw<info->minimum || raw>info->maximum) { mfx_append(out,capacity,used,"?"); return true; }
    if(info->scale>1) {
        int32_t whole=raw/info->scale, fraction=raw%info->scale;
        if(fraction<0) fraction=-fraction;
        used=mfx_append_i32(out,capacity,used,whole);
        if(info->decimals) {
            used=mfx_append(out,capacity,used,".");
            int32_t divisor=info->scale/10;
            for(unsigned i=0;i<info->decimals;i++) {
                int32_t digit=divisor>0 ? fraction/divisor : 0;
                char d[2]={(char)('0'+(digit%10)),0};
                used=mfx_append(out,capacity,used,d);
                if(divisor>1) fraction%=divisor;
                divisor/=10;
            }
        }
    } else used=mfx_append_i32(out,capacity,used,raw);
    if(info->unit && info->unit[0]) {
        used=mfx_append(out,capacity,used," ");
        (void)mfx_append(out,capacity,used,info->unit);
    }
    return true;
}

int32_t sonicell_mfx_param_adjust(const sonicell_mfx_param_info_t *info, int32_t raw, int delta)
{
    if(!info) return raw;
    if(info->discrete_count) {
        unsigned index=0;
        for(unsigned i=0;i<info->discrete_count;i++) if(raw==info->discrete_values[i]) { index=i; break; }
        int next=(int)index+delta;
        if(next<0) next=0;
        if(next>=(int)info->discrete_count) next=(int)info->discrete_count-1;
        return info->discrete_values[next];
    }
    int64_t next=(int64_t)raw+(int64_t)delta*(info->step>0?info->step:1);
    if(next<info->minimum) next=info->minimum;
    if(next>info->maximum) next=info->maximum;
    return (int32_t)next;
}

int sonicell_mfx_param_percent(const sonicell_mfx_param_info_t *info, int32_t raw)
{
    if(!info) return 0;
    if(info->discrete_count) {
        for(unsigned i=0;i<info->discrete_count;i++)
            if(raw==info->discrete_values[i])
                return info->discrete_count<=1u ? 0 : (int)((i*100u+(info->discrete_count-1u)/2u)/(info->discrete_count-1u));
        return 0;
    }
    if(info->maximum<=info->minimum) return 0;
    if(raw<info->minimum) raw=info->minimum;
    if(raw>info->maximum) raw=info->maximum;
    return (int)(((int64_t)(raw-info->minimum)*100 + (info->maximum-info->minimum)/2) /
                 (info->maximum-info->minimum));
}
