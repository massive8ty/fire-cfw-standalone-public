/* v0.40: the key + scale (hold NOTE), the scale layouts, CHORD mode's chords and MUTE mode's pad maps.
 * PURE logic (no hardware, no globals): main.c calls it, keys_test.c checks it on the Pi.
 *
 * Key + scale follow Novation's Launchpad X (the owner has one; read 2026-11-30 from Novation's pages): 16 scales in the
 * X's own order, the root picked on a little piano, chromatic or scale layout. CHORD mode's chord row follows the
 * Launchpad Pro MK3 (one-pad diatonic chords + user chord slots filled by holding a slot and playing the notes).
 * MUTE mode follows the MPC1000 OS2XL TRACK MUTE page (tap = mute, SOLO + tap = solo, ALL MUTE, CLEAR, mute groups). */
#ifndef KEYS_H
#define KEYS_H
#include <stdint.h>

#define KEY_SCALES 16
#define KEY_DEFAULT_SCALE 1                 /* Major (index in KEY_NAME): what a save made before v0.40 shows */
extern const char *const KEY_NAME[KEY_SCALES];   /* <= 10 characters each (the screen) */

int key_len(int sc);                        /* notes in the scale (5-8) */
int key_iv(int sc, int i);                  /* the i-th note's semitones above the root, i = 0 .. len-1 */
/* What a note is in the key: 0 outside, 1 in the scale, 2 the root. */
int key_class(int root, int sc, int note);
/* The root note at or below `near` (root 0-11 = C .. B). */
int key_base(int root, int near);
/* Scale degree deg (0 = base itself, len = an octave up ...) counted up from base (a root note). */
int key_deg_note(int base, int sc, int deg);

/* NOTE mode's layout = the Launchpad X's Note settings (v0.40d): CHROMATIC or SCALE, plus an OVERLAP for each.
 * Novation: "An overlap of 5 means that the leftmost pad on a row will play the same note as the sixth pad across on
 * the row below" (overlap 2-5 "finger"; Sequential = no overlap: chromatic rows run on linearly, scale rows each start
 * an octave above the one below, v0.40e). In SCALE mode only the key's notes are on the pads and the overlap counts
 * scale notes. Both modes start on the key's root, bottom left (v0.40e, as on his X; GRID = octave, SHIFT + GRID = the root).
 * Stored in ONE byte (G.note_layout): bits 0-1 = mode (0 chromatic, else scale: a pre-v0.40d save's "scale A / B" = 1 / 2
 * stays a scale layout), bits 2-4 the chromatic overlap, bits 5-7 the scale overlap, each coded so that 0 = the owner's
 * own setup (the owner, 2026-12-01: chromatic = bass strings, 5 semitones; scale = Sequential, an octave a row; v0.40d had
 * scale 3 finger as code 0, so that save now reads Sequential). Overlap index 0-4 = Sequential, 2, 3, 4, 5. */
#define OV_N 5
int nl_scale(int v);                        /* 1 = scale mode */
int nl_ov(int v, int scale);                /* the overlap index (0-4) of that mode */
int nl_set(int v, int scale, int ov);       /* v with the mode = scale and that mode's overlap = ov (ov < 0 = keep it) */
/* The note on pad (r, c) of a rows x 16 grid (r = 0 the top row), or -1 (off the MIDI range). base = the bottom-left
 * note (scale mode: the key's root at or below it); ov = the overlap index. */
int key_grid_note(int scale, int ov, int base, int root, int sc, int r, int c, int rows);

/* CHORD mode's chord row (16 pads): 0-6 the key's chords on degrees 1-7, 7 = chord I an octave up, 8-15 the user slots. */
#define CH_DIATONIC 8
#define CH_SLOTS 8
/* The triad on degree deg: the scale's notes deg, deg + 2, deg + 4 counted from base (out[0] = its root). */
void key_triad(int base, int sc, int deg, uint8_t out[3]);
enum { KQ_MAJ, KQ_MIN, KQ_OTHER };          /* the colour of a chord pad (Launchpad: major blue, minor purple, else green) */
int key_quality(const uint8_t n[3]);
/* A user slot = 3 bytes {root + 1 (0 = empty), 2nd, 3rd} (signed semitones from the root, 0 = none): exactly what a
 * melodic step stores, so a slot records as one step. From up to 3 played notes (any order, duplicates ignored). */
int cslot_make(const uint8_t *notes, int n, uint8_t out[4]);   /* 1 = a chord made, 0 = no notes (v0.43: up to 4 notes) */
int cslot_notes(const uint8_t s[4], uint8_t out[4]);           /* the slot's notes (root first); 0 = an empty slot */

/* MUTE mode v0.41 legacy map (kept for migration/tests). */
int mute_pad_index(int r, int c);           /* legacy 0-31 track display position */
int mute_pat_pad(int r, int c);             /* legacy 0-31 pattern index */
/* MUTE mode 56-track physical map: columns 0-13 are four tracks each, bottom-to-top;
 * columns 14-15 are the eight visible pattern slots, bottom-to-top then left-to-right. */
int mute56_track_pad(int r, int c);         /* 0-55 logical display position, -1 outside track area */
int mute56_pattern_slot(int r, int c);      /* 0-7 visible slot, -1 outside pattern area */
int mute56_track_id(int display);           /* 0-31 = T1-T32, 32-55 = M33-M56; -1 invalid */
/* Mute timing: when a mute / solo made while playing lands. 0 = at once, 1 = the next beat, 2 = the next bar. */
enum { MT_NOW, MT_BEAT, MT_BAR, MT_N };
int mute_due(int timing, uint32_t g);       /* does step g (counted from the start, 16 per bar) take queued mutes? */
/* Choke groups (v0.41; were v0.40's mute groups, same bytes): one number per track (0 = none, 1-8), two tracks to a byte; 56 tracks = 28 bytes. */
int mgrp_get(const uint8_t *a, int i);
void mgrp_set(uint8_t *a, int i, int grp);
/* Fixed four-track MUTE column. For a non-STACK trigger, return the other non-STACK
 * tracks in its column that must be switched off; STACK triggers return zero. */
uint64_t mute56_exclusive_off_mask(int track, uint64_t stack_mask);
uint64_t mute56_trigger_mask(int track, uint64_t muted_mask, uint64_t stack_mask);
/* Global STACK membership, persisted in the legacy 4-bit-per-track field.
 * Existing nonzero choke assignments read as STACK on migration. */
int stack56_get(const uint8_t *a, int track);
void stack56_set(uint8_t *a, int track, int enabled);

#endif
