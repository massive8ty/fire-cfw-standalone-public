/* Tests the production flash compactor: global settings, sparse patterns and crash record survive an erase. */
#include <stdio.h>
#include <string.h>
#include "steps.h"
#include "store2.h"
#include "compact.h"

static uint8_t flash[S2_AREA_SIZE];
const uint8_t *store_area = flash;
bool store_hw_erase(void) { memset(flash, 0xFF, sizeof flash); return true; }
bool store_hw_program(uint32_t off, const uint32_t *w, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        uint32_t d; memcpy(&d, flash + off + 4 * i, 4); d &= w[i]; memcpy(flash + off + 4 * i, &d, 4);
    }
    return true;
}
static int failures, checks;
#define CHECK(x, msg) do { checks++; if (!(x)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

static uint8_t global_record[568];
static const int pat_ids[ST_PATTERNS] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
static bool pat_keep(int p)
{
    if (steps_pattern_size(p)) return true;
    for (int t = 0; t < ST_TRACKS; t++) if (steps_len[p][t]) return true;
    return false;
}
static uint32_t pat_len(int p) { return steps_record_len(p); }
static void pat_reader(const void *ctx, uint32_t off, uint8_t *dst, uint32_t n)
{
    steps_record_read(*(const int *)ctx, off, dst, n);
}
int main(void)
{
    store_hw_erase(); store2_scan(); steps_clear_all();
    memset(global_record, 0x5A, sizeof global_record);
    steps_set(0, 0, 0, 2, 0);
    steps_set(3, 17, 5, 2, 60);
    CHECK(store2_append(S2_KIND_GLOBAL, global_record, sizeof global_record), "write initial global record");
    CHECK(store2_append(CP_KIND_PAT, "old", 3), "write initial pattern record");
    static uint8_t crash[CP_CRASH_LEN];
    for (int i = 0; i < CP_CRASH_LEN; i++) crash[i] = (uint8_t)(i + 1);
    compact_t c = {global_record, sizeof global_record, ST_PATTERNS, pat_keep, pat_len, pat_reader, pat_ids, crash};
    uint32_t kept = 0;
    CHECK(compact_run(&c, &kept) == CP_OK, "compaction succeeds");
    store2_scan();
    uint32_t len = 0;
    const uint8_t *g = store2_ptr(S2_KIND_GLOBAL, &len);
    CHECK(g && len == sizeof global_record && !memcmp(g, global_record, len), "global settings preserved byte for byte");
    int patterns_ok = 1, count = 0;
    for (int p = 0; p < ST_PATTERNS; p++) {
        const uint8_t *r = store2_ptr(CP_KIND_PAT + p, &len);
        if (pat_keep(p)) {
            count++;
            if (!r || len != pat_len(p)) patterns_ok = 0;
            else { static uint8_t b[S2_MAX_RECORD]; pat_reader(&p, 0, b, len); if (memcmp(r, b, len)) patterns_ok = 0; }
        } else if (r) patterns_ok = 0;
    }
    CHECK(patterns_ok && count == 2, "only non-empty patterns preserved byte for byte");
    const uint8_t *cr = store2_ptr(CP_KIND_CRASH, &len);
    CHECK(cr && len == CP_CRASH_LEN && !memcmp(cr, crash, len), "crash record preserved");
    c.crash = 0;
    CHECK(compact_run(&c, &kept) == CP_OK, "compaction without crash succeeds");
    store2_scan();
    CHECK(!store2_ptr(CP_KIND_CRASH, &len), "stale crash record is dropped when none is supplied");
    printf("compact_test: %s (%d checks)\n", failures ? "FAILED" : "all passed", checks);
    return failures ? 1 : 0;
}
