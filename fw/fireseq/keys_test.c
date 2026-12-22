/* v0.40 key / scale / chord / MUTE-mode rules (keys.c, THE code main.c runs), on the host.
 *   gcc -O2 -Wall -Wextra -I. -fsanitize=bounds -fsanitize-undefined-trap-on-error keys_test.c keys.c -o kt && ./kt */
#include <stdio.h>
#include <string.h>
#include "keys.h"

static int fails, checks;
#define EXPECTED 52
#define CHECK(c, ...) do { checks++; if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

int main(void)
{
    /* the 16 scales */
    int ok = 1;
    for (int s = 0; s < KEY_SCALES; s++) {
        if (strlen(KEY_NAME[s]) > 10 || key_iv(s, 0) != 0) ok = 0;
        for (int i = 1; i < key_len(s); i++) if (key_iv(s, i) <= key_iv(s, i - 1) || key_iv(s, i) > 11) ok = 0;
    }
    CHECK(ok, "every scale starts on its root, rises, stays inside an octave; every name fits the screen (10)");
    CHECK(!strcmp(KEY_NAME[0], "Minor") && !strcmp(KEY_NAME[1], "Major") && !strcmp(KEY_NAME[15], "Hirajoshi"),
          "the Launchpad X's order: Minor, Major ... Hirajoshi");
    CHECK(key_len(1) == 7 && key_iv(1, 2) == 4 && key_iv(1, 6) == 11, "Major = 0 2 4 5 7 9 11");
    CHECK(key_len(0) == 7 && key_iv(0, 2) == 3 && key_iv(0, 5) == 8, "Minor = 0 2 3 5 7 8 10");
    CHECK(key_len(9) == 5 && key_len(7) == 8 && key_len(8) == 6, "minor pentatonic 5 notes, bebop Dorian 8, blues 6");
    CHECK(KEY_DEFAULT_SCALE == 1, "a save from before v0.40 (zero) shows Major");
    /* what a note is in the key */
    CHECK(key_class(0, 1, 60) == 2 && key_class(0, 1, 64) == 1 && key_class(0, 1, 61) == 0, "C major: C root, E in, C# out");
    CHECK(key_class(9, 0, 57) == 2 && key_class(9, 0, 60) == 1 && key_class(9, 0, 61) == 0, "A minor: A root, C in, C# out");
    CHECK(key_class(2, 1, 1) == 1 && key_class(2, 1, 2) == 2, "below the root works too (C# in D major)");
    /* base / degrees */
    CHECK(key_base(0, 50) == 48 && key_base(9, 50) == 45 && key_base(2, 50) == 50, "the root at or below a note");
    CHECK(key_deg_note(48, 1, 0) == 48 && key_deg_note(48, 1, 6) == 59 && key_deg_note(48, 1, 7) == 60 && key_deg_note(48, 1, 9) == 64,
          "degrees count up through the octaves (7 = the root an octave up)");
    CHECK(key_deg_note(48, 9, 5) == 60, "a 5-note scale: degree 5 is the octave");
    /* v0.40d NOTE layout = the Launchpad X's Note settings: chromatic / scale + an overlap each */
    CHECK(!nl_scale(0) && nl_ov(0, 0) == 4 && nl_ov(0, 1) == 0,
          "a zero byte = his setup (v0.40e): chromatic 5 finger (bass strings); scale mode Sequential (an octave a row)");
    CHECK(nl_scale(1) && nl_scale(2) && nl_ov(1, 1) == 0 && nl_ov(2, 1) == 0 && nl_ov(2, 0) == 4,
          "an old save's scale A / B (1 / 2) opens in scale mode with the default overlaps");
    ok = 1;
    for (int v = 0; v < 256; v++) for (int m = 0; m < 2; m++) for (int o = 0; o < OV_N; o++) {
        int w = nl_set(v, m, o);
        if (w < 0 || w > 255 || nl_scale(w) != m || nl_ov(w, m) != o || nl_ov(w, !m) != nl_ov(v, !m)) ok = 0;
        if (nl_ov(v, m) < 0 || nl_ov(v, m) >= OV_N || nl_ov(nl_set(v, !nl_scale(v), -1), nl_scale(v)) != nl_ov(v, nl_scale(v))) ok = 0;
    }
    CHECK(ok, "setting one mode's overlap keeps the other's; flipping the mode keeps both overlaps; any byte reads in range");
    CHECK(key_grid_note(0, 4, 48, 0, 1, 3, 0, 4) == 48 && key_grid_note(0, 4, 48, 0, 1, 2, 0, 4) == 53
          && key_grid_note(0, 4, 48, 0, 1, 3, 5, 4) == 53 && key_grid_note(0, 4, 48, 0, 1, 0, 15, 4) == 48 + 15 + 15,
          "chromatic 5 finger = rows a 4th (5 semitones) apart, the old NOTE layout (bottom-left = base, top-right base + 30)");
    CHECK(key_grid_note(0, 1, 48, 0, 1, 2, 0, 4) == 50 && key_grid_note(0, 0, 48, 0, 1, 2, 0, 4) == 64
          && key_grid_note(0, 0, 48, 0, 1, 3, 15, 4) == 63,
          "chromatic 2 finger = rows 2 apart; Sequential = one run (the next row goes on from the row below's end)");
    CHECK(key_grid_note(1, 2, 50, 7, 1, 3, 0, 4) == 43 && key_grid_note(1, 2, 50, 7, 1, 2, 0, 4) == 48
          && key_grid_note(1, 2, 50, 7, 1, 3, 3, 4) == 48 && key_grid_note(1, 2, 50, 7, 1, 3, 7, 4) == 55,
          "scale 3 finger in G major: bottom-left = G (the root at or below base), the row up starts on the 4th scale note (C), a 4th");
    CHECK(key_grid_note(1, 4, 48, 0, 1, 2, 0, 4) == key_grid_note(1, 4, 48, 0, 1, 3, 5, 4),
          "Novation: overlap 5 = a row's leftmost pad plays the sixth pad across on the row below");
    CHECK(key_grid_note(1, 0, 48, 0, 1, 2, 0, 4) == 60 && key_grid_note(1, 0, 48, 0, 1, 3, 7, 4) == 60
          && key_grid_note(1, 0, 48, 0, 9, 2, 0, 4) == 60 && key_grid_note(1, 0, 48, 0, 9, 3, 5, 4) == 60
          && key_grid_note(1, 0, 48, 0, 7, 2, 0, 4) == 60 && key_grid_note(1, 0, 48, 0, 7, 3, 8, 4) == 60,
          "v0.40e scale Sequential = each row an octave up (7 notes: the 8th pad = the next row's first; 5 notes: the 6th; 8: the 9th)");
    CHECK(key_grid_note(0, 4, 50, 7, 1, 3, 0, 4) == 43 && key_grid_note(0, 4, 50, 7, 1, 2, 0, 4) == 48
          && key_grid_note(0, 4, 48, 0, 1, 3, 0, 4) == 48,
          "v0.40e chromatic starts on the key's root too (G major near D3: bottom-left G2, the row up C3; C major: C3 as before)");
    ok = 1;
    for (int o = 0; o < OV_N; o++) for (int r = 0; r < 4; r++) for (int c = 0; c < 16; c++) {
        int n = key_grid_note(1, o, 48, 9, 0, r, c, 4);
        if (n >= 0 && key_class(9, 0, n) == 0) ok = 0;
    }
    CHECK(ok, "scale mode only ever plays notes in the key (every overlap)");
    CHECK(key_grid_note(1, 4, 120, 0, 1, 0, 15, 4) == -1 && key_grid_note(0, 4, 120, 0, 1, 0, 15, 4) == -1
          && key_grid_note(1, 4, 1, 11, 1, 3, 0, 4) == 11 && key_grid_note(0, 4, 48, 0, 1, 4, 0, 4) == -1,
          "past note 127: no note; never below note 0 (B root at base 1 -> note 11, B-1); off the grid: no note");
    /* chords */
    uint8_t t[3];
    key_triad(48, 1, 0, t);
    CHECK(t[0] == 48 && t[1] == 52 && t[2] == 55 && key_quality(t) == KQ_MAJ, "C major degree 1 = C E G, major");
    key_triad(48, 1, 1, t);
    CHECK(t[0] == 50 && t[1] == 53 && t[2] == 57 && key_quality(t) == KQ_MIN, "degree 2 = D F A, minor");
    key_triad(48, 1, 6, t);
    CHECK(t[0] == 59 && t[1] == 62 && t[2] == 65 && key_quality(t) == KQ_OTHER, "degree 7 = B D F, diminished");
    key_triad(48, 1, 7, t);
    CHECK(t[0] == 60 && t[1] == 64 && t[2] == 67, "pad 8 (degree 'len') = chord I an octave up");
    key_triad(57, 0, 2, t);
    CHECK(t[0] == 60 && key_quality(t) == KQ_MAJ, "A minor degree 3 = C major");
    /* user chord slots */
    uint8_t s[4], n[4], in1[4] = {67, 60, 64, 60};   /* (v0.43: slots are 4 bytes) */
    CHECK(cslot_make(in1, 4, s) && s[0] == 61 && s[1] == 4 && s[2] == 7, "a slot from notes in any order: root + 1, +4, +7 (duplicates ignored)");
    CHECK(cslot_notes(s, n) == 3 && n[0] == 60 && n[1] == 64 && n[2] == 67, "and back to its notes");
    uint8_t in2[1] = {50};
    CHECK(cslot_make(in2, 1, s) && cslot_notes(s, n) == 1 && n[0] == 50, "one note = a one-note slot");
    uint8_t z[4] = {0, 0, 0, 0};
    CHECK(!cslot_make(in2, 0, s) && !s[0] && cslot_notes(z, n) == 0, "no notes: an empty slot; an empty slot plays nothing");
    uint8_t in4[5] = {71, 60, 67, 64, 74};
    CHECK(cslot_make(in4, 5, s) && s[0] == 61 && s[1] == 4 && s[2] == 7 && s[3] == 11 && cslot_notes(s, n) == 4 && n[3] == 71,
          "v0.43: a slot keeps 4 notes (Cmaj7 from any order: +4 +7 +11), the 5th is dropped");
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

    printf("keys_test: %d passed, %d failed (expected %d)\n", checks - fails, fails, EXPECTED);
    return fails || checks != EXPECTED;
}
