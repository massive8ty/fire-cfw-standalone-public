/* Flash compaction: rewrite the global settings, non-empty patterns and the latest crash record. */
#ifndef COMPACT_H
#define COMPACT_H
#include <stdint.h>
#include <stdbool.h>
#include "store2.h"

#define CP_KIND_PAT 17
#define CP_KIND_CRASH 61
#define CP_CRASH_LEN 64

typedef struct {
    const void *global; uint32_t global_len;
    int npat;
    bool (*pat_keep)(int p);
    uint32_t (*pat_len)(int p);
    s2_reader pat_reader; const int *pat_ids;
    const void *crash;
} compact_t;

enum { CP_FAIL = 0, CP_OK = 1 };
int compact_run(const compact_t *c, uint32_t *kept);
#endif
