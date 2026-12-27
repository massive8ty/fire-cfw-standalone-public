/* Independent 56-track MUTE and STACK logic. No NOTE/CHORD dependencies. */
#ifndef MUTE_H
#define MUTE_H
#include <stdint.h>
int mute_pad_index(int r, int c);
int mute_pat_pad(int r, int c);
int mute56_track_pad(int r, int c);
int mute56_pattern_slot(int r, int c);
int mute56_track_id(int display);
enum { MT_NOW, MT_BEAT, MT_BAR, MT_PATTERN, MT_N };
int mute_due(int timing, uint32_t g);
int mgrp_get(const uint8_t *a, int i);
void mgrp_set(uint8_t *a, int i, int grp);
uint64_t mute56_exclusive_off_mask(int track, uint64_t stack_mask);
uint64_t mute56_trigger_mask(int track, uint64_t muted_mask, uint64_t stack_mask);
int stack56_get(const uint8_t *a, int track);
void stack56_set(uint8_t *a, int track, int enabled);
#endif
