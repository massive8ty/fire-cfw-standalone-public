/* Host test for steps.c (sparse step storage), on the Pi:
 *   gcc -O2 -Wall -fsanitize=bounds -fsanitize-undefined-trap-on-error -o steps_test steps_test.c steps.c && ./steps_test
 * Every operation is mirrored on a plain dense model (a full step_t per step), and the two must
 * agree after each one: random writes/removals, byte-only edits, pattern copies and clears, save-
 * record round trips, a full pool, malformed records, v0.10 (v1) records, and records written
 * with other entry sizes (older = shorter, future = longer). */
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
    if (!mel(t)) { v.note = 0; v.ch2 = v.ch3 = v.ch4 = 0; v.held = 0; }   /* (a drum step keeps its start, v0.49) */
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
    if (fmt != 3) nt = ST_TRACKS_V2;
    if (fmt != 1) { alt[0] = (uint8_t)fmt; alt[1] = (uint8_t)dsz; alt[2] = (uint8_t)msz; alt[3] = fmt == 3 ? (uint8_t)nt : 0; o = 4; }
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
            if (mel(dst)) { full[1]=v.note; full[2]=v.cond; full[3]=v.lock; full[4]=(uint8_t)v.ch2; full[5]=(uint8_t)v.ch3; full[6]=v.vel; full[7]=(uint8_t)v.ch4; full[8]=v.off; full[9]=(uint8_t)v.held; full[10]=(uint8_t)(v.held >> 8); }
            else { full[1]=v.cond; full[2]=v.lock; full[3]=v.vel; full[4]=v.off; full[5]=0xEE; }
            uint32_t sz = mel(dst) ? msz : dsz;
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
        else { if (dsz < 2) v->cond=0; if (dsz < 3) v->lock=0; if (dsz < 4) v->vel=0; if (dsz < 5) v->off=0; }
    }
}

