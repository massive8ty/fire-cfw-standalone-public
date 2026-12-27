/* MUTE / STACK regression tests, isolated from retired NOTE/CHORD logic. */
#include <stdio.h>
#include <string.h>
#include "mute.h"
static int fails, checks;
#define EXPECTED 19
#define CHECK(c, ...) do { checks++; if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
int main(void)
{
    int ok = 1;
    /* MUTE mode */
    CHECK(mute_pad_index(3, 0) == 0 && mute_pad_index(3, 7) == 7 && mute_pad_index(2, 0) == 8 && mute_pad_index(0, 7) == 31,
          "v0.41 track pads: rows of 8 from the bottom (T1-T8 bottom left .. M1-M8 on top)");
    ok = 1;
    int seen[32] = {0};
    for (int r = 0; r < 4; r++) for (int c = 0; c < 16; c++) { int i = mute_pad_index(r, c); if (i >= 0) seen[i]++; if (c >= 8 && i >= 0) ok = 0; }
    for (int i = 0; i < 32; i++) if (seen[i] != 1) ok = 0;
    CHECK(ok, "every track on exactly one pad, none on the right half");
    ok = 1;
    int seenp[32] = {0};
    for (int r = 0; r < 4; r++) for (int c = 0; c < 16; c++) { int p = mute_pat_pad(r, c); if (p >= 0) seenp[p]++; if (c < 8 && p >= 0) ok = 0; }
    for (int i = 0; i < 32; i++) if (seenp[i] != 1) ok = 0;
    CHECK(ok && mute_pat_pad(3, 8) == 0 && mute_pat_pad(0, 15) == 31 && mute_pat_pad(2, 8) == 8,
          "v0.41 pattern pads: the right half, 1-8 on the bottom row .. 25-32 on top, each once");
    CHECK(mute_due(MT_NOW, 5) && mute_due(MT_BEAT, 8) && !mute_due(MT_BEAT, 9) && mute_due(MT_BAR, 32) && !mute_due(MT_BAR, 20),
          "timing: at once / on a beat (every 4 steps) / on a bar (every 16)");
    CHECK(mute56_track_pad(3, 0) == 0 && mute56_track_pad(0, 0) == 3
          && mute56_track_pad(3, 1) == 4 && mute56_track_pad(0, 13) == 55,
          "v0.56 MUTE track columns: four tracks bottom-to-top, then left-to-right");
    CHECK(mute56_pattern_slot(3, 14) == 0 && mute56_pattern_slot(3, 15) == 1
          && mute56_pattern_slot(0, 14) == 6 && mute56_pattern_slot(0, 15) == 7
          && mute56_pattern_slot(2, 13) == -1,
          "v0.56 MUTE pattern slots: eight visible pads in the rightmost two columns");
    CHECK(mute56_track_id(0) == 0 && mute56_track_id(31) == 31
          && mute56_track_id(32) == 32 && mute56_track_id(55) == 55 && mute56_track_id(56) == -1,
          "v0.56 logical track IDs are contiguous T1-T32 then M33-M56");
    uint8_t g[28];
    memset(g, 0, sizeof g);
    mgrp_set(g, 0, 9); mgrp_set(g, 1, 0); mgrp_set(g, 31, 9); mgrp_set(g, 55, 9);
    mgrp_set(g, 2, 7); /* a former choke-group value is not a supported setting */
    CHECK(mgrp_get(g, 0) == 9 && mgrp_get(g, 1) == 0 && mgrp_get(g, 31) == 9 && mgrp_get(g, 55) == 9 && mgrp_get(g, 2) == 0 && mgrp_get(g, 56) == 0,
          "STACK-only field: 9 enables, 0 disables, former choke values are inactive and invalid tracks are safe");

    CHECK(mute56_exclusive_off_mask(0, 0) == UINT64_C(0x0E), "non-STACK T1 evicts only T2-T4 in its own column");
    CHECK(mute56_exclusive_off_mask(2, UINT64_C(1) << 1) == UINT64_C(0x09), "STACK peer is preserved while other non-STACK peers are evicted");
    CHECK(mute56_exclusive_off_mask(4, 0) == UINT64_C(0xE0) && mute56_exclusive_off_mask(55, 0) == (UINT64_C(7) << 52), "each of 14 columns is independent, including M53-M56");

    memset(g, 0, sizeof g);
    stack56_set(g, 0, 1); stack56_set(g, 1, 0); stack56_set(g, 55, 1);
    CHECK(stack56_get(g, 0) && !stack56_get(g, 1) && stack56_get(g, 55),
          "STACK membership toggles independently across all 56 storage tracks");
    CHECK(mgrp_get(g, 0) == 9 && mgrp_get(g, 1) == 0 && mgrp_get(g, 55) == 9,
          "STACK state persists in the existing compact per-track save field");
    mgrp_set(g, 2, 7);
    CHECK(!stack56_get(g, 2) && mgrp_get(g, 2) == 0, "former choke-group values are not retained as active settings");
    stack56_set(g, -1, 1); stack56_set(g, 56, 1);
    CHECK(!stack56_get(g, -1) && !stack56_get(g, 56), "out-of-range STACK access is safe");

    CHECK(mute56_trigger_mask(0, 0, 0) == 1, "tapping active non-STACK track mutes it without activating a peer");
    CHECK(mute56_trigger_mask(1, UINT64_C(1) << 1, 0) == UINT64_C(0x0D), "tapping muted non-STACK track activates it and mutes its three peers");
    CHECK(mute56_trigger_mask(1, UINT64_C(0x0B), UINT64_C(1) << 2) == UINT64_C(0x09),
          "active STACK peer remains active when a muted non-STACK track is selected");
    CHECK(mute56_trigger_mask(2, UINT64_C(0x05), UINT64_C(1) << 2) == 1,
          "STACK track toggles independently without muting its peers");

    printf("mute_test: %d passed, %d failed (expected %d)\n", checks - fails, fails, EXPECTED);
    return fails || checks != EXPECTED;
}
