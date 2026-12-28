#include "roland_sysex.h"

size_t sonicell_dt1_build(uint8_t *out, size_t capacity, uint8_t device_id,
                          const uint8_t address[4], const uint8_t *data,
                          size_t data_length)
{
    size_t i;
    unsigned sum = 0;
    size_t total;

    if (data_length > (size_t)-1 - 13u) return 0u;
    total = data_length + 13u;

    if (!out || !address || device_id > 0x7fu ||
        (data_length != 0u && !data) || capacity < total) return 0u;

    for (i = 0; i < 4u; ++i) {
        if (address[i] > 0x7fu) return 0u;
        sum += address[i];
    }
    for (i = 0; i < data_length; ++i) {
        if (data[i] > 0x7fu) return 0u;
        sum += data[i];
    }

    out[0] = 0xf0u;
    out[1] = 0x41u;
    out[2] = device_id;
    out[3] = 0x00u;
    out[4] = 0x00u;
    out[5] = 0x25u;                 /* SonicCell model ID */
    out[6] = 0x12u;                 /* DT1 */
    for (i = 0; i < 4u; ++i) out[7u + i] = address[i];
    for (i = 0; i < data_length; ++i) out[11u + i] = data[i];
    out[11u + data_length] = (uint8_t)((128u - (sum & 0x7fu)) & 0x7fu);
    out[12u + data_length] = 0xf7u;
    return total;
}


size_t sonicell_rq1_build(uint8_t *out, size_t capacity, uint8_t device_id,
                          const uint8_t address[4], const uint8_t size[4])
{
    unsigned sum = 0;
    if (!out || !address || !size || capacity < 17u || device_id > 0x7fu) return 0u;
    for (unsigned i = 0; i < 4u; ++i) {
        if (address[i] > 0x7fu || size[i] > 0x7fu) return 0u;
        sum += address[i] + size[i];
    }
    out[0]=0xf0u; out[1]=0x41u; out[2]=device_id;
    out[3]=0x00u; out[4]=0x00u; out[5]=0x25u; out[6]=0x11u;
    for (unsigned i=0;i<4u;++i) { out[7u+i]=address[i]; out[11u+i]=size[i]; }
    out[15]=(uint8_t)((128u-(sum&0x7fu))&0x7fu);
    out[16]=0xf7u;
    return 17u;
}
