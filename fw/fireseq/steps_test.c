/* Host test for steps.c (sparse step storage), on the Pi:
 *   gcc -O2 -Wall -fsanitize=bounds -fsanitize-undefined-trap-on-error -o steps_test steps_test.c steps.c && ./steps_test
 * Every operation is mirrored on a plain dense model (a full step_t per step), and the two must
 * agree after each one: random writes/removals, byte-only edits, pattern copies and clears, save-
 * record round trips, a full pool, malformed records, and records written with other entry
 * sizes (older = shorter, future = longer). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "steps.h"

static step_t ref[ST_PATTERNS][ST_TRACKS][ST_MAXSTEPS];
static uint8_t refl[ST_PATTERNS][ST_TRACKS];
static int fails, checks;
static int last_copy_src = -1, last_copy_dst = -1;
static uint32_t last_copy_ssz, last_copy_dsz;
#define CHECK(c, msg) do { checks++; if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

static int mel(int t) { return st_mel(t); }
static step_t norm(int t, step_t v)                 /* what the store keeps of a write */
{
    if (!(v.b & 3)) { memset(&v, 0, sizeof v); return v; }
    if (!mel(t)) { v.note = 0; v.ch2 = v.ch3 = v.ch4 = 0; }   /* drum entries keep start and gate length */
    return v;
}
static uint32_t ref_used(void)
{
    uint32_t u = 0;
    for (int p = 0; p < ST_PATTERNS; p++) for (int t = 0; t < ST_TRACKS; t++) {
        int any = 0;
        for (int s = 0; s < ST_MAXSTEPS; s++) if (ref[p][t][s].b & 3) { u += mel(t) ? ST_MEL_SIZE : ST_DRUM_SIZE; any = 1; }
        if (any) u += ST_MAPB;                      /* v0.39s: a track with steps carries its map in the pool; an empty one nothing */
    }
    return u;
}
static int agree_detail(const char *where, int op, int kind, int ap, int at, int as)
{
    for (int p = 0; p < ST_PATTERNS; p++) for (int t = 0; t < ST_TRACKS; t++) {
        if (steps_len[p][t] != refl[p][t]) {
            printf("  %s op=%d kind=%d: length mismatch P%d T%d stored=%u model=%u\\n",
                   where, op, kind, p + 1, t + 1, steps_len[p][t], refl[p][t]);
            return 0;
        }
        for (int s = 0; s < ST_MAXSTEPS; s++) {
            step_t v; steps_read(p, t, s, &v);
            if (v.b != ref[p][t][s].b || v.note != ref[p][t][s].note || v.cond != ref[p][t][s].cond || v.lock != ref[p][t][s].lock || v.ch2 != ref[p][t][s].ch2 || v.ch3 != ref[p][t][s].ch3 || v.vel != ref[p][t][s].vel || v.ch4 != ref[p][t][s].ch4 || v.off != ref[p][t][s].off || v.held != ref[p][t][s].held) {
                const step_t *m = &ref[p][t][s];
                printf("  %s op=%d kind=%d action P%d T%d step=%d: first mismatch P%d T%d step=%d\\n",
                       where, op, kind, ap + 1, at + 1, as + 1, p + 1, t + 1, s + 1);
                printf("    stored b/note/cond/lock/vel/off/held=%u/%u/%u/%u/%u/%u/%u; model=%u/%u/%u/%u/%u/%u/%u\\n",
                       v.b,v.note,v.cond,v.lock,v.vel,v.off,v.held,
                       m->b,m->note,m->cond,m->lock,m->vel,m->off,m->held);
                return 0;
            }
        }
    }
    uint32_t actual = steps_used(), expected = ref_used();
    if (actual != expected) {
        printf("  %s op=%d kind=%d: pool size stored=%u model=%u\\n", where, op, kind, actual, expected);
        return 0;
    }
    return 1;
}
static int agree(void) { return agree_detail("check", -1, -1, -1, -1, -1); }
static step_t rnd_step(void)
{
    step_t v = {(uint8_t)rand(), (uint8_t)(rand() % 128), (uint8_t)(rand() % 16), (uint8_t)(rand() % 129), (int8_t)(rand() % 49 - 24), (int8_t)(rand() % 49 - 24), (uint8_t)(rand() % 128), (int8_t)(rand() % 49 - 24), (uint8_t)rand(), (uint16_t)(rand() % (ST_HELD_MAX + 1))};   /* (vel: v0.40, ch4: v0.43, start + held: v0.49) */
    return v;
}
static void ref_copy(int src, int dst) { memcpy(ref[dst], ref[src], sizeof ref[dst]); memcpy(refl[dst], refl[src], sizeof refl[dst]); }

static uint8_t rec[ST_REC_HDR + ST_POOL + 64];
static uint32_t read_record(int p)
{
    uint32_t len = steps_record_len(p);
    for (uint32_t o = 0; o < len; o += 7) steps_record_read(p, o, rec + o, len - o < 7 ? len - o : 7);   /* odd chunks */
    return len;
}

/* Build legacy-format records from the new dense model, translating each new track
   back to the corresponding old on-disk track position. */
static uint8_t alt[ST_REC_HDR + 10 * ST_TRACKS * ST_MAXSTEPS];
static uint32_t build_record(int p, int fmt, int nt, uint32_t dsz, uint32_t msz)
{
    uint32_t o = 0;
    if (fmt != 3 && fmt != 4) nt = ST_TRACKS_V2;
    alt[0] = (uint8_t)fmt; alt[1] = (uint8_t)dsz; alt[2] = (uint8_t)msz; alt[3] = (fmt == 3 || fmt == 4) ? (uint8_t)nt : 0; o = 4;
    for (int t = 0; t < nt; t++) {
        int dst = steps_legacy_track_target(fmt, t);
        alt[o++] = dst >= 0 ? refl[p][dst] : 0;
    }
    for (int t = 0; t < nt; t++) {
        int dst = steps_legacy_track_target(fmt, t);
        for (int w = 0; w < 4; w++) {
            uint32_t m = 0;
            if (dst >= 0) for (int bit = 0; bit < 32; bit++)
                if (ref[p][dst][w * 32 + bit].b & 3) m |= 1u << bit;
            for (int k = 0; k < 4; k++) alt[o++] = (uint8_t)(m >> (8 * k));
        }
    }
    for (int t = 0; t < nt; t++) {
        int dst = steps_legacy_track_target(fmt, t);
        if (dst < 0) continue;
        for (int s = 0; s < ST_MAXSTEPS; s++) {
            step_t v = ref[p][dst][s];
            if (!(v.b & 3)) continue;
            uint8_t full[12] = {v.b, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xCD};
            int source_mel = fmt == 4 ? mel(dst) : (t >= 16 && t < 24);
            if (source_mel) { full[1]=v.note; full[2]=v.cond; full[3]=v.lock; full[4]=(uint8_t)v.ch2; full[5]=(uint8_t)v.ch3; full[6]=v.vel; full[7]=(uint8_t)v.ch4; full[8]=v.off; full[9]=(uint8_t)v.held; full[10]=(uint8_t)(v.held >> 8); }
            else { full[1]=v.cond; full[2]=v.lock; full[3]=v.vel; full[4]=v.off; full[5]=(uint8_t)v.held; full[6]=(uint8_t)(v.held >> 8); }
            uint32_t sz = source_mel ? msz : dsz;
            for (uint32_t k = 0; k < sz; k++) alt[o++] = full[k];
        }
    }
    return o;
}
/* Apply legacy truncation and track-index migration to the dense reference model. */
static void ref_truncate(int p, int fmt, int nt, uint32_t dsz, uint32_t msz)
{
    step_t migrated[ST_TRACKS][ST_MAXSTEPS];
    uint8_t lengths[ST_TRACKS] = {0};
    memset(migrated, 0, sizeof migrated);
    for (int src = 0; src < nt; src++) {
        int dst = steps_legacy_track_target(fmt, src);
        if (dst < 0) continue;
        memcpy(migrated[dst], ref[p][dst], sizeof migrated[dst]);
        lengths[dst] = refl[p][dst];
    }
    memcpy(ref[p], migrated, sizeof migrated);
    memcpy(refl[p], lengths, sizeof lengths);
    for (int t = 0; t < ST_TRACKS; t++) for (int s = 0; s < ST_MAXSTEPS; s++) {
        step_t *v = &ref[p][t][s];
        if (!(v->b & 3)) continue;
        if (mel(t)) { if (msz < 2) v->note=0; if (msz < 3) v->cond=0; if (msz < 4) v->lock=0; if (msz < 5) v->ch2=0; if (msz < 6) v->ch3=0; if (msz < 7) v->vel=0; if (msz < 8) v->ch4=0; if (msz < 9) v->off=0; if (msz < 10) v->held=0; else if (msz < 11) v->held &= 0xFF; }
        else { if (dsz < 2) v->cond=0; if (dsz < 3) v->lock=0; if (dsz < 4) v->vel=0; if (dsz < 5) v->off=0; if (dsz < 6) v->held=0; else if (dsz < 7) v->held &= 0xFF; }
    }
}

int main(void)
{
    CHECK(steps_legacy_track_target(2, 0) == 0 && steps_legacy_track_target(2, 15) == 15 &&
          steps_legacy_track_target(2, 23) == 39,
          "v2 migration preserves T1-T16 and moves legacy M1-M8 to M33-M40 storage");
    CHECK(steps_legacy_track_target(3, 24) == 16 && steps_legacy_track_target(3, 31) == 23,
          "v3 migration preserves legacy T17-T24 identities");
    CHECK(steps_legacy_track_target(3, 16) == 32 && steps_legacy_track_target(3, 23) == 39,
          "v3 migration moves legacy M1-M8 without renaming them as T tracks");
    CHECK(steps_legacy_track_source(3, 0) == 0 && steps_legacy_track_source(3, 15) == 15 &&
          steps_legacy_track_source(3, 16) == 24 && steps_legacy_track_source(3, 23) == 31 &&
          steps_legacy_track_source(3, 32) == 16 && steps_legacy_track_source(3, 39) == 23,
          "reverse legacy mapping preserves T1-T24 and M1-M8 identities");
    CHECK(steps_legacy_track_source(3, 24) == -1 && steps_legacy_track_source(3, 31) == -1 &&
          steps_legacy_track_source(3, 40) == -1 && steps_legacy_track_source(3, 55) == -1 &&
          steps_legacy_track_source(3, -1) == -1 && steps_legacy_track_source(2, 32) == -1,
          "new tracks and invalid indexes have no legacy source");
    CHECK(steps_legacy_track_target(3, 32) == -1 && steps_legacy_track_target(2, 24) == -1 &&
          steps_legacy_track_target(5, 0) == -1 && steps_legacy_track_target(4, 0) == 0 &&
          steps_legacy_track_target(4, 55) == 55 && steps_legacy_track_target(2, -1) == -1,
          "legacy migration rejects unsupported formats and out-of-range track indexes");
    srand(12345);
    steps_clear_all();
    CHECK(agree() && steps_used() == 0, "empty");
    {
        steps_clear_all(); memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
        step_t d0 = {.b=2, .cond=7, .lock=91, .vel=117, .off=3, .held=321};
        step_t d1 = {.b=3, .cond=11, .lock=42, .vel=88, .off=5, .held=654};
        step_t m0 = {.b=2, .note=60, .cond=9, .lock=12, .ch2=4, .ch3=-7, .vel=111, .ch4=12, .off=2, .held=321};
        step_t m1 = {.b=3, .note=84, .cond=6, .lock=22, .ch2=-3, .ch3=8, .vel=73, .ch4=-12, .off=5, .held=654};
        steps_len[0][2] = refl[0][2] = 48;
        steps_len[0][ST_MEL_FIRST] = refl[0][ST_MEL_FIRST] = 48;
        CHECK(steps_write(0, 2, 1, &d0) && steps_write(0, 2, 18, &d1)
              && steps_write(0, 2, 35, &d0) && steps_write(0, 2, 70, &d1),
              "prepare drum bars with a hidden step beyond the loop");
        ref[0][2][1] = norm(2, d0); ref[0][2][18] = norm(2, d1);
        ref[0][2][35] = norm(2, d0); ref[0][2][70] = norm(2, d1);
        CHECK(steps_write(0, ST_MEL_FIRST, 3, &m0) && steps_write(0, ST_MEL_FIRST, 20, &m1)
              && steps_write(0, ST_MEL_FIRST, 39, &m0),
              "prepare melodic bars with full chord and timing data");
        ref[0][ST_MEL_FIRST][3] = norm(ST_MEL_FIRST, m0);
        ref[0][ST_MEL_FIRST][20] = norm(ST_MEL_FIRST, m1);
        ref[0][ST_MEL_FIRST][39] = norm(ST_MEL_FIRST, m0);

        int copied = steps_insert_bar(0, 2, 0) && steps_insert_bar(0, ST_MEL_FIRST, 0);
        if (copied) {
            memset(ref[0][2], 0, sizeof ref[0][2]);
            ref[0][2][1] = norm(2, d0); ref[0][2][17] = norm(2, d0);
            ref[0][2][34] = norm(2, d1); ref[0][2][51] = norm(2, d0);
            ref[0][2][86] = norm(2, d1);
            memset(ref[0][ST_MEL_FIRST], 0, sizeof ref[0][ST_MEL_FIRST]);
            ref[0][ST_MEL_FIRST][3] = norm(ST_MEL_FIRST, m0);
            ref[0][ST_MEL_FIRST][19] = norm(ST_MEL_FIRST, m0);
            ref[0][ST_MEL_FIRST][36] = norm(ST_MEL_FIRST, m1);
            ref[0][ST_MEL_FIRST][55] = norm(ST_MEL_FIRST, m0);
            steps_len[0][2] = refl[0][2] = 64;
            steps_len[0][ST_MEL_FIRST] = refl[0][ST_MEL_FIRST] = 64;
        }
        CHECK(copied && agree(), "duplicate bar inserts a full copy and shifts later drum/melodic steps, preserving every field");

        int removed = steps_delete_bar(0, 2, 1) && steps_delete_bar(0, ST_MEL_FIRST, 1);
        if (removed) {
            memset(ref[0][2], 0, sizeof ref[0][2]);
            ref[0][2][1] = norm(2, d0); ref[0][2][18] = norm(2, d1);
            ref[0][2][35] = norm(2, d0); ref[0][2][70] = norm(2, d1);
            memset(ref[0][ST_MEL_FIRST], 0, sizeof ref[0][ST_MEL_FIRST]);
            ref[0][ST_MEL_FIRST][3] = norm(ST_MEL_FIRST, m0);
            ref[0][ST_MEL_FIRST][20] = norm(ST_MEL_FIRST, m1);
            ref[0][ST_MEL_FIRST][39] = norm(ST_MEL_FIRST, m0);
            steps_len[0][2] = refl[0][2] = 48;
            steps_len[0][ST_MEL_FIRST] = refl[0][ST_MEL_FIRST] = 48;
        }
        CHECK(removed && agree(), "delete bar closes the gap on drum and melodic tracks without losing later step attributes");
        CHECK(!steps_insert_bar(0, 2, 7) && !steps_delete_bar(0, 2, 7),
              "bar operations reject positions outside the track's current length");
        steps_clear_all(); memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
    }
    {
        step_t d = {2, 0, 0, 0, 0, 0}, m = {2, 60, 0, 0, 0, 0}, off = {0, 0, 0, 0, 0, 0};
        CHECK(steps_room() == ST_POOL, "room: an empty pool has all its room free");
        steps_write(0, 0, 5, &d);
        CHECK(steps_room() == ST_POOL - ST_MAPB - ST_DRUM_SIZE, "room: a track's first drum step takes its map (16) + ST_DRUM_SIZE bytes (v0.40: 4)");
        steps_write(0, 0, 9, &d);
        CHECK(steps_room() == ST_POOL - ST_MAPB - 2 * ST_DRUM_SIZE, "room: the next drum step on that track takes ST_DRUM_SIZE bytes");
        steps_write(0, ST_MEL_FIRST, 5, &m);
        CHECK(steps_room() == ST_POOL - 2 * ST_MAPB - 2 * ST_DRUM_SIZE - ST_MEL_SIZE, "room: a melodic track's first step takes 16 + ST_MEL_SIZE bytes (v0.40: 7)");
        steps_saved[1] = 100;                       /* a pattern whose saved record is bigger than what is live still holds its room */
        CHECK(steps_room() == ST_POOL - 2 * ST_MAPB - 2 * ST_DRUM_SIZE - ST_MEL_SIZE - 100, "room: a pattern counts as the larger of its live size and its saved record");
        steps_saved[1] = 0;
        steps_write(0, 0, 5, &off);
        CHECK(steps_room() == ST_POOL - 2 * ST_MAPB - ST_DRUM_SIZE - ST_MEL_SIZE && !steps_track_empty(0), "room: removing one of two steps keeps the map");
        steps_write(0, 0, 9, &off); steps_write(0, ST_MEL_FIRST, 5, &off);
        CHECK(steps_room() == ST_POOL && agree() && steps_used() == 0 && steps_track_empty(0), "room: removing a track's last step gives its map back too");
        steps_write(3, 31, 127, &d);                /* the last block of all (its map must land at the end of the pool) */
        steps_write(3, 31, 0, &d);
        CHECK(steps_get(3, 31, 127) == 2 && steps_get(3, 31, 0) == 2 && steps_used() == ST_MAPB + 2 * ST_DRUM_SIZE && steps_pattern_size(3) == steps_used(),
              "the very last (pattern, track): map + 2 steps, read back in step order");
        steps_write(3, 31, 127, &off); steps_write(3, 31, 0, &off);
        CHECK(steps_used() == 0 && steps_pattern_size(3) == 0, "and emptied again");
        {
            step_t drum = {.b=2, .cond=3}, mel0 = {.b=2, .note=48}, mel1 = {.b=3, .note=84};
            steps_clear_all();
            steps_len[0][23] = 17; steps_len[0][24] = 33;
            steps_len[0][31] = 49; steps_len[0][32] = 65; steps_len[0][55] = 127;
            bool ok = steps_write(0, 23, 3, &drum) && steps_write(0, 24, 3, &drum)
                   && steps_write(0, 31, 3, &drum) && steps_write(0, 32, 3, &mel0)
                   && steps_write(0, 55, 3, &mel1);
            step_t got23, got24, got31, got32, got55;
            ok = ok && steps_read(0, 23, 3, &got23) && steps_read(0, 24, 3, &got24)
                    && steps_read(0, 31, 3, &got31) && steps_read(0, 32, 3, &got32)
                    && steps_read(0, 55, 3, &got55);
            CHECK(ok && got23.b == drum.b && got24.b == drum.b && got31.b == drum.b
                  && got32.note == 48 && got55.note == 84
                  && steps_len[0][23] == 17 && steps_len[0][24] == 33
                  && steps_len[0][31] == 49 && steps_len[0][32] == 65
                  && steps_len[0][55] == 127,
                  "56-track boundary identities T24/T25, T32/M33 and M56 retain independent steps and lengths");
            steps_clear_all();
        }
    }
    {
        steps_clear_all(); memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
        steps_len[0][2] = refl[0][2] = 8;
        steps_len[0][ST_MEL_FIRST] = refl[0][ST_MEL_FIRST] = 8;
        step_t d0 = {.b=2, .cond=7, .lock=91, .vel=117, .off=3};
        step_t d3 = {.b=3, .cond=11, .lock=42, .vel=88, .off=5};
        step_t d7 = {.b=1, .cond=4, .lock=17, .vel=64, .off=9};
        step_t dh = {.b=2, .cond=2, .lock=33, .vel=99, .off=12};
        step_t m1 = {.b=3, .note=60, .cond=9, .lock=12, .ch2=4, .ch3=-7, .vel=111, .ch4=12, .off=2, .held=321};
        step_t m6 = {.b=2, .note=67, .cond=6, .lock=22, .ch2=-3, .ch3=8, .vel=73, .ch4=-12, .off=5, .held=654};
        steps_write(0, 2, 0, &d0); ref[0][2][0] = norm(2, d0);
        steps_write(0, 2, 3, &d3); ref[0][2][3] = norm(2, d3);
        steps_write(0, 2, 7, &d7); ref[0][2][7] = norm(2, d7);
        steps_write(0, 2, 12, &dh); ref[0][2][12] = norm(2, dh); /* hidden beyond the loop: must not move */
        steps_write(0, ST_MEL_FIRST, 1, &m1); ref[0][ST_MEL_FIRST][1] = norm(ST_MEL_FIRST, m1);
        steps_write(0, ST_MEL_FIRST, 6, &m6); ref[0][ST_MEL_FIRST][6] = norm(ST_MEL_FIRST, m6);
        int okrot = steps_rotate_track(0, 2, 1) && steps_rotate_track(0, ST_MEL_FIRST, -1);
        memset(ref[0][2], 0, sizeof ref[0][2]);
        ref[0][2][1] = norm(2, d0); ref[0][2][4] = norm(2, d3); ref[0][2][0] = norm(2, d7); ref[0][2][12] = norm(2, dh);
        memset(ref[0][ST_MEL_FIRST], 0, sizeof ref[0][ST_MEL_FIRST]);
        ref[0][ST_MEL_FIRST][0] = norm(ST_MEL_FIRST, m1); ref[0][ST_MEL_FIRST][5] = norm(ST_MEL_FIRST, m6);
        CHECK(okrot && agree(), "track rotation preserves every drum/melodic field, wraps within length, and leaves hidden steps in place");
        CHECK(steps_rotate_track(0, 2, -1) && steps_rotate_track(0, ST_MEL_FIRST, 1), "inverse rotations succeed");
        memset(ref[0][2], 0, sizeof ref[0][2]);
        ref[0][2][0] = norm(2, d0); ref[0][2][3] = norm(2, d3); ref[0][2][7] = norm(2, d7); ref[0][2][12] = norm(2, dh);
        memset(ref[0][ST_MEL_FIRST], 0, sizeof ref[0][ST_MEL_FIRST]);
        ref[0][ST_MEL_FIRST][1] = norm(ST_MEL_FIRST, m1); ref[0][ST_MEL_FIRST][6] = norm(ST_MEL_FIRST, m6);
        CHECK(agree(), "inverse rotation restores the original pattern exactly");
        steps_clear_pattern(0); memset(steps_len[0], 0, sizeof steps_len[0]); memset(ref[0], 0, sizeof ref[0]); memset(refl[0], 0, sizeof refl[0]);
    }

    {   /* an untouched store holds no maps: every pattern size 0, every record = head + no data */
        int empty = 1;
        for (int p = 0; p < ST_PATTERNS; p++) if (steps_pattern_size(p) || steps_record_len(p) != ST_REC_HDR) empty = 0;
        CHECK(empty, "an empty track / pattern takes no pool bytes at all (its record is the bare head)");
    }
    step_t one = {2, 60, 0, 0, 0, 0};
    CHECK(steps_get(0, 0, 200) == 0 && !steps_write(0, 0, 200, &one) && !steps_write(ST_PATTERNS, 0, 0, &one), "out of range is refused");

    int ok = 1;
    for (int i = 0; i < 40000; i++) {
        int p = rand() % ST_PATTERNS, t = rand() % ST_TRACKS, s = rand() % ST_MAXSTEPS, op = rand() % 100;
        step_t v = rnd_step();
        if (op < 2) v.b &= ~3;
        if (op < 50) { if (steps_write(p, t, s, &v)) ref[p][t][s] = norm(t, v); }
        else if (op < 60) {                         /* steps_set: keeps the other fields of a lit step */
            if (steps_set(p, t, s, v.b, v.note)) {
                step_t r = ref[p][t][s]; if (!(r.b & 3)) memset(&r, 0, sizeof r);
                r.b = v.b; r.note = v.note; ref[p][t][s] = norm(t, r);
            }
        } else if (op < 66) {
            if (steps_set_byte(p, t, s, v.b)) { step_t r = ref[p][t][s]; if (!(r.b & 3)) memset(&r, 0, sizeof r); r.b = v.b; ref[p][t][s] = norm(t, r); }
        } else if (op < 90) { step_t z = {0}; if (steps_write(p, t, s, &z)) ref[p][t][s] = norm(t, z); }
        else if (op < 93) { uint8_t l = (uint8_t)(rand() % 129); steps_len[p][t] = l; refl[p][t] = l; }
        else if (op < 95) { int q = rand() % ST_PATTERNS; last_copy_src = p; last_copy_dst = q; last_copy_ssz = steps_pattern_size(p); last_copy_dsz = steps_pattern_size(q); if (steps_copy_pattern(p, q) && p != q) ref_copy(p, q); }
        else if (op < 96) { steps_clear_pattern(p); memset(ref[p], 0, sizeof ref[p]); }
        else {
            int q = rand() % ST_PATTERNS;
            uint32_t len = read_record(p);
            if (steps_record_load(q, rec, len) && p != q) ref_copy(p, q);
        }
        if (!agree_detail("after operation", i, op, p, t, s)) {
            ok = 0;
            printf("    last copy %d -> %d, sizes %u -> %u\\n",
                   last_copy_src, last_copy_dst, last_copy_ssz, last_copy_dsz);
            break;
        }
    }
    CHECK(ok && agree(), "40000 random writes / copies / clears / record round trips agree with the dense model");
    CHECK(steps_note(0, 3, 0) == 0, "drum tracks have no note");

    int te = 1;
    for (int t = 0; t < ST_TRACKS; t++) {
        int e = 1;
        for (int p = 0; p < ST_PATTERNS; p++) for (int s = 0; s < ST_MAXSTEPS; s++) if (ref[p][t][s].b & 3) e = 0;
        if (e != steps_track_empty(t)) te = 0;
    }
    CHECK(te, "track_empty matches");

    /* other formats and entry sizes: v2 (24 tracks: v0.11-v0.28, the saves on the Fire), short
       and future longer entries, a v3 with fewer tracks than today */
    {
        int fine = 1;
        const uint32_t sizes[][4] = {{2, 24, 1, 2}, {2, 24, 2, 4}, {2, 24, 3, 6}, {2, 24, 4, 8},
                                     {3, 32, 3, 6}, {3, 32, 4, 8}, {3, 28, 3, 6},
                                     {3, 32, 4, 7}, {3, 32, 5, 9}, {3, 32, 4, 8}, {3, 32, 5, 10}, {3, 32, 4, 9}, {3, 32, 5, 11}, {3, 32, 6, 12}, {4, 56, 7, 11}};   /* {format, tracks, dsz, msz}; v0.40-v0.42 = 4 / 7, v0.43 = 4 / 8 (+ ch4), v0.49 = 5 / 11 (+ start, held); format 4 = 7 / 11 (+ drum held) */
        for (int k = 0; k < (int)(sizeof sizes / sizeof sizes[0]); k++) {
            int p = 2, q = 5;
            uint32_t n = build_record(p, (int)sizes[k][0], (int)sizes[k][1], sizes[k][2], sizes[k][3]);
            bool r = steps_record_load(q, alt, n);
            if (!r) { printf("  sizes case %d refused\n", k); fine = 0; continue; }
            ref_copy(p, q); ref_truncate(q, (int)sizes[k][0], (int)sizes[k][1], sizes[k][2], sizes[k][3]);
            if (!agree()) { printf("  sizes case %d disagrees\n", k); fine = 0; }
        }
        CHECK(fine, "v2 / v3 / v4 records, older/shorter and future/longer entries, load as a prefix, the rest zero");
        int had24 = 0;                              /* (the cases above are only meaningful if tracks 24-31 had steps) */
        for (int t = ST_TRACKS_V2; t < ST_TRACKS; t++) for (int s = 0; s < ST_MAXSTEPS; s++) if (ref[2][t][s].b & 3) had24 = 1;
        CHECK(had24, "pattern 3 has steps on tracks 25-32 (so a 24-track record really leaves them empty)");
        uint32_t n = build_record(1, 2, 24, 3, 6);
        alt[0] = 1;
        CHECK(!steps_record_load(4, alt, n), "a record with an unknown format byte is refused");
        alt[0] = 2; alt[3] = 24;
        CHECK(!steps_record_load(4, alt, n), "a v2 record whose byte 3 is not 0 is refused");
        n = build_record(1, 3, 32, 3, 6);
        alt[3] = ST_TRACKS + 1;
        CHECK(!steps_record_load(4, alt, n), "a v3 record with more tracks than the firmware has is refused (never cut)");
        alt[3] = 0;
        CHECK(!steps_record_load(4, alt, n), "a v3 record with 0 tracks is refused");
        CHECK(agree(), "and changes nothing");
    }

    /* Cross-pattern track copy preserves the source and all step attributes, replacing only the destination track. */
    {
        steps_clear_all(); memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
        step_t a = {1, 67, 3, 99, 4, 7, 111, 11, 23, 640};
        step_t b = {2, 42, 5, 88, 0, 0, 77, 0, 9, 256};
        int ok = steps_write(2, 40, 7, &a) && steps_write(2, 40, 63, &b)
              && steps_write(5, 40, 3, &b) && steps_write(5, 41, 11, &a);
        if (ok) { ref[2][40][7] = norm(40,a); ref[2][40][63] = norm(40,b);
                  ref[5][40][3] = norm(40,b); ref[5][41][11] = norm(41,a);
                  refl[2][40] = 96; refl[5][40] = 32; refl[5][41] = 64; }
        steps_len[2][40] = refl[2][40]; steps_len[5][40] = refl[5][40]; steps_len[5][41] = refl[5][41];
        ok = ok && steps_copy_track_between(2, 40, 5, 41);
        if (ok) { memcpy(ref[5][41], ref[2][40], sizeof ref[5][41]); refl[5][41] = refl[2][40]; }
        CHECK(ok && agree(), "cross-pattern copy duplicates all source steps and length into destination track");
        step_t got;
        CHECK(steps_read(5, 41, 7, &got) && got.note == a.note && got.ch2 == a.ch2 && got.ch3 == a.ch3
              && got.ch4 == a.ch4 && got.vel == a.vel && got.off == a.off && got.held == a.held,
              "cross-pattern copy preserves melodic note, chord, velocity, timing and held attributes");
        CHECK(steps_get(5, 40, 3) == b.b && steps_get(2, 40, 63) == b.b,
              "cross-pattern copy leaves source and neighbouring destination tracks unchanged");
        {
            step_t before[ST_MAXSTEPS], got_before;
            for (int i = 0; i < ST_MAXSTEPS; i++)
                if (!steps_read(5, 41, i, &before[i])) memset(&before[i], 0, sizeof before[i]);
            uint8_t old_len = steps_len[5][41];
            uint16_t old_saved = steps_saved[5];
            steps_saved[5] = ST_POOL; /* force the destination reservation check to refuse */
            bool refused = !steps_copy_track_between(2, 40, 5, 41);
            int same = steps_len[5][41] == old_len;
            for (int i = 0; i < ST_MAXSTEPS; i++) {
                if (!steps_read(5, 41, i, &got_before)) memset(&got_before, 0, sizeof got_before);
                if (memcmp(&got_before, &before[i], sizeof got_before)) same = 0;
            }
            steps_saved[5] = old_saved;
            CHECK(refused && same, "cross-pattern capacity refusal leaves destination data and length unchanged");
        }
        ok = steps_copy_track_between(5, 41, 5, 42);
        if (ok) { memcpy(ref[5][42], ref[5][41], sizeof ref[5][42]); refl[5][42] = refl[5][41]; }
        CHECK(ok && agree(), "same-pattern cross-copy entry point uses the existing track-copy behaviour");
    }

    /* 56-track integration boundary: cross-pattern copy of the final melodic track (M56)
       must preserve all fields, source data, and its independent length. */
    {
        steps_clear_all(); memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
        step_t last = {.b=3, .note=91, .cond=13, .lock=77, .ch2=-5, .ch3=7,
                       .vel=119, .ch4=-12, .off=31, .held=1536};
        step_t neighbour = {.b=2, .note=48, .vel=60};
        int ok = steps_write(7, 55, 127, &last) && steps_write(9, 54, 12, &neighbour);
        if (ok) {
            ref[7][55][127] = norm(55, last);
            ref[9][54][12] = norm(54, neighbour);
            refl[7][55] = 128; refl[9][54] = 32;
            steps_len[7][55] = 128; steps_len[9][54] = 32;
            ok = steps_copy_track_between(7, 55, 9, 55);
            if (ok) { memcpy(ref[9][55], ref[7][55], sizeof ref[9][55]); refl[9][55] = refl[7][55]; }
        }
        step_t got;
        CHECK(ok && agree(), "M56 cross-pattern copy preserves the final track's data and 128-step length");
        CHECK(steps_read(9, 55, 127, &got) && got.note == last.note && got.cond == last.cond
              && got.lock == last.lock && got.ch2 == last.ch2 && got.ch3 == last.ch3
              && got.vel == last.vel && got.ch4 == last.ch4 && got.off == last.off
              && got.held == last.held,
              "M56 copy retains note, condition, lock, chord, velocity, start and held fields");
        CHECK(steps_get(7, 55, 127) == last.b && steps_get(9, 54, 12) == neighbour.b,
              "M56 copy leaves source and adjacent M55 destination data unchanged");
    }

    /* Cross-type copies retain common step data and use destination entry sizing.
       Runtime note translation (the drum track's assigned note) is covered in main.c. */
    {
        steps_clear_all(); memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
        steps_len[0][0] = 32; steps_len[0][32] = 32; steps_len[0][1] = 32;
        step_t a = {2, 0, 3, 17, 0, 0, 91, 0, 7, 0};
        step_t b = {3, 64, 5, 29, 7, -5, 113, 12, 11, 640};
        CHECK(steps_write(0, 0, 3, &a) && steps_write(0, 0, 19, &a),
              "prepare drum source for T -> M copy");
        CHECK(steps_copy_track_between(0, 0, 0, 32),
              "T -> M copy succeeds using melodic destination sizing");
        step_t got;
        CHECK(steps_read(0, 32, 3, &got) && got.b == a.b && got.cond == a.cond
              && got.lock == a.lock && got.vel == a.vel && got.off == a.off,
              "T -> M retains common step controls and timing");
        CHECK(steps_read(0, 32, 3, &got) && got.note == 0,
              "T -> M leaves melodic note assignment for runtime translation");
        CHECK(steps_write(0, 32, 7, &b) && steps_write(0, 32, 23, &b),
              "prepare melodic source for M -> T copy");
        CHECK(steps_copy_track_between(0, 32, 0, 1),
              "M -> T copy succeeds using drum destination sizing");
        CHECK(steps_read(0, 1, 7, &got) && got.b == b.b && got.cond == b.cond
              && got.lock == b.lock && got.vel == b.vel && got.off == b.off,
              "M -> T retains common step controls and timing");
        CHECK(steps_read(0, 1, 7, &got) && got.note == 0 && got.ch2 == 0
              && got.ch3 == 0 && got.ch4 == 0 && got.held == b.held,
              "M -> T discards melodic note/chord fields but preserves the drum gate length");
        steps_clear_all(); memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
    }

    /* The full-pool copy test isolates live pool capacity. Earlier record round-trip
       tests deliberately leave saved reservations behind; those reservations are a
       separate boot-safety invariant and must not influence this physical-pool test. */
    memset(steps_saved, 0, sizeof steps_saved);

    /* fill the pool: the refused write changes nothing */
    int full = 0, unchanged = 1;
    for (int i = 0; i < 400000 && !full; i++) {
        int p = rand() % ST_PATTERNS, t = rand() % ST_TRACKS, s = rand() % ST_MAXSTEPS;
        step_t v = rnd_step(); v.b |= 1;
        if (steps_write(p, t, s, &v)) ref[p][t][s] = norm(t, v);
        else { full = 1; if (!agree()) unchanged = 0; }
    }
    CHECK(full && steps_used() <= ST_POOL && steps_used() > ST_POOL - ST_MAPB - ST_MEL_SIZE, "pool fills up to its size");
    CHECK(unchanged, "a refused write leaves everything as it was");
    CHECK(steps_room() == ST_POOL - steps_used() && steps_room() < ST_MAPB + ST_MEL_SIZE, "room: a full pool has less room than the biggest single write needs (steps_room agrees with steps_used)");
    {
        int p = 0, t = 0, n = refl[p][t] ? refl[p][t] : 16;
        step_t before[ST_MAXSTEPS]; memcpy(before, ref[p][t], sizeof before);
        int have = 0; for (int s = 0; s < n; s++) if (before[s].b & 3) have++;
        int rotated = steps_rotate_track(p, t, 1);
        if (rotated && have) {
            memset(ref[p][t], 0, sizeof ref[p][t]);
            for (int s = 0; s < ST_MAXSTEPS; s++) {
                int d = s < n ? (s + 1) % n : s;
                ref[p][t][d] = before[s];
            }
        }
        CHECK(rotated && agree(), "rotation succeeds at full-pool pressure without allocating temporary space");
    }

    {
        int src = 0, dst = 1;
        uint32_t ssz = steps_pattern_size(src), dsz = steps_pattern_size(dst);   /* (pool bytes, maps included) */
        uint32_t used_before = steps_used();
        bool expected = used_before - dsz + ssz <= ST_POOL;
        bool r = steps_copy_pattern(src, dst);
        CHECK(r == expected, "copy under full-pool pressure: allowed exactly when replacement fits");
        if (r) ref_copy(src, dst);
        CHECK(agree(), "after the copy attempt");
    }

    /* malformed records are refused without touching anything */
    {
        uint32_t len = read_record(3);
        CHECK(!steps_record_load(2, rec, len - 1), "truncated record refused");
        CHECK(!steps_record_load(2, rec, ST_REC_HDR - 1), "too-short record refused");
        if (len > ST_REC_HDR) {
            uint8_t keep = rec[ST_REC_HDR];
            rec[ST_REC_HDR] &= ~3;
            CHECK(!steps_record_load(2, rec, len), "record with an 'off' step byte refused");
            rec[ST_REC_HDR] = keep;
        }
        CHECK(agree(), "refused records changed nothing");
        uint8_t past[4];
        steps_record_read(3, len, past, 4);
        CHECK(past[0] == 0xFF && past[3] == 0xFF, "reading past a record's end gives 0xFF");
    }

    /* v0.12: whatever was last SAVED always fits back into the pool together (a pattern counts as
       max(live, saved)). Random edits + random saves, and at checkpoints: reboot from the saved set. */
    {
        static uint8_t saved_rec[ST_PATTERNS][ST_REC_HDR + ST_POOL];
        static uint32_t saved_len[ST_PATTERNS];
        static uint8_t live_rec[ST_PATTERNS][ST_REC_HDR + ST_POOL];
        steps_clear_all(); memset(steps_saved, 0, sizeof steps_saved);
        memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
        for (int p = 0; p < ST_PATTERNS; p++) { saved_len[p] = read_record(p); memcpy(saved_rec[p], rec, saved_len[p]); }
        int boots_ok = 1, refused = 0;
        for (int i = 0; i < 60000 && boots_ok; i++) {
            int p = rand() % ST_PATTERNS, op = rand() % 1000;
            if (op < 950) {                         /* add steps (mostly), so the pool runs full */
                int t = rand() % ST_TRACKS, s = rand() % ST_MAXSTEPS;
                step_t v = rnd_step(); v.b |= 1;
                if (!steps_write(p, t, s, &v)) refused++;
            } else if (op < 952) {                  /* a pattern is cleared but NOT saved */
                steps_clear_pattern(p);
            } else if (op < 990) {                  /* save pattern p */
                saved_len[p] = read_record(p); memcpy(saved_rec[p], rec, saved_len[p]);
                steps_saved[p] = (uint16_t)steps_pattern_size(p);   /* as main.c does: pool bytes (maps included) */
            } else {                                /* reboot from the saved set, then put the live state back */
                for (int q = 0; q < ST_PATTERNS; q++) { uint32_t l = read_record(q); memcpy(live_rec[q], rec, l); }
                uint8_t lens_back[ST_PATTERNS][ST_TRACKS]; memcpy(lens_back, steps_len, sizeof lens_back);
                steps_clear_all();
                for (int q = 0; q < ST_PATTERNS; q++) if (!steps_record_load(q, saved_rec[q], saved_len[q])) boots_ok = 0;
                steps_clear_all();
                for (int q = 0; q < ST_PATTERNS; q++) {
                    uint32_t l = ST_REC_HDR; /* recompute the live record length from its maps */
                    for (int t = 0; t < ST_TRACKS; t++) for (int w = 0; w < 4; w++) {
                        const uint8_t *m = live_rec[q] + 4 + ST_TRACKS + t * 16 + w * 4;
                        uint32_t x = (uint32_t)m[0] | (uint32_t)m[1] << 8 | (uint32_t)m[2] << 16 | (uint32_t)m[3] << 24;
                        int c = 0; while (x) { c += x & 1; x >>= 1; }
                        l += (uint32_t)c * (mel(t) ? ST_MEL_SIZE : ST_DRUM_SIZE);
                    }
                    if (!steps_record_load(q, live_rec[q], l)) boots_ok = 0;
                }
                memcpy(steps_len, lens_back, sizeof lens_back);
            }
        }
        CHECK(refused > 0, "the pool ran full during the run (the case that matters)");
        CHECK(boots_ok, "after any mix of edits, unsaved clears and saves, the saved set always loads back");
        memset(steps_saved, 0, sizeof steps_saved);
        steps_clear_all();
        memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
    }

    /* v0.29: the bulk record copy is byte for byte the record a save writes */
    {
        int same = 1;
        static uint8_t fast[ST_REC_HDR + ST_POOL];
        for (int i = 0; i < 3000; i++) {            /* some content first (the store was just cleared) */
            int p = rand() % ST_PATTERNS, t = rand() % ST_TRACKS, s = rand() % ST_MAXSTEPS;
            step_t v = rnd_step(); v.b |= 1;
            steps_write(p, t, s, &v);
            if (i % 50 == 0) steps_len[p][t] = (uint8_t)(rand() % 129);
        }
        for (int p = 0; p < ST_PATTERNS; p++) {
            uint32_t len = read_record(p), n = steps_record_copy(p, fast);
            if (n != len || memcmp(fast, rec, len)) same = 0;
        }
        CHECK(same, "steps_record_copy == steps_record_read for every pattern");
        steps_clear_all();
    }

    /* clear everything, then rebuild a pattern from a saved record into an empty store */
    {
        uint32_t len = read_record(5);
        static uint8_t keep[ST_REC_HDR + ST_POOL]; memcpy(keep, rec, len);
        steps_clear_all();
        memset(ref, 0, sizeof ref); memset(refl, 0, sizeof refl);
        CHECK(steps_record_load(0, keep, len), "record loads into an empty store");
        uint32_t len2 = read_record(0);
        CHECK(len2 == len && !memcmp(rec, keep, len), "and saves back byte-identical");
    }

    printf("%d checks, %s\n", checks, fails ? "FAILED" : "ALL PASSED");
    return fails != 0;
}
