#include "mute.h"

int mute_pad_index(int r, int c)
{
    if (r < 0 || r > 3 || c < 0 || c > 7) return -1;
    return (3 - r) * 8 + c;
}

int mute_pat_pad(int r, int c)
{
    if (r < 0 || r > 3 || c < 8 || c > 15) return -1;
    return (3 - r) * 8 + c - 8;
}

int mute56_track_pad(int r, int c)
{
    if (r < 0 || r > 3 || c < 0 || c > 13) return -1;
    return c * 4 + (3 - r);
}

int mute56_pattern_slot(int r, int c)
{
    if (r < 0 || r > 3 || c < 14 || c > 15) return -1;
    return (3 - r) * 2 + (c - 14);
}

int mute56_track_id(int display)
{
    return display >= 0 && display < 56 ? display : -1;
}

int mute_due(int timing, uint32_t g)
{
    if (timing == MT_BEAT) return g % 4 == 0;
    if (timing == MT_BAR) return g % 16 == 0;
    if (timing == MT_PATTERN) return 0; /* main.c supplies the active pattern's actual end boundary */
    return 1;
}

/* The former choke-group nibble is now a binary STACK flag: 9 = STACK,
 * 0 = not STACK. Old values 1-8 are deliberately ignored and cleared on write. */
int mgrp_get(const uint8_t *a, int i)
{
    if (i < 0 || i >= 56) return 0;
    return ((a[i >> 1] >> ((i & 1) * 4)) & 15) == 9 ? 9 : 0;
}

void mgrp_set(uint8_t *a, int i, int grp)
{
    if (i < 0 || i >= 56 || (grp != 0 && grp != 9)) return;
    int sh = (i & 1) * 4;
    a[i >> 1] = (uint8_t)((a[i >> 1] & ~(15 << sh)) | (grp << sh));
}

uint64_t mute56_exclusive_off_mask(int track, uint64_t stack_mask)
{
    if (track < 0 || track >= 56) return 0;
    uint64_t selected = UINT64_C(1) << track;
    if (stack_mask & selected) return 0;       /* STACK tracks layer; they never evict peers. */
    int first = (track / 4) * 4;
    uint64_t column = UINT64_C(15) << first;
    return column & ~stack_mask & ~selected;
}

/* STACK is the only meaning of this field. Any former choke-group value reads as off. */
int stack56_get(const uint8_t *a, int track)
{
    return mgrp_get(a, track) == 9;
}

void stack56_set(uint8_t *a, int track, int enabled)
{
    mgrp_set(a, track, enabled ? 9 : 0);
}

/* Desired mute mask after a MUTE-pad trigger. A non-STACK active track may be
 * muted; selecting a muted non-STACK track makes it the sole active non-STACK
 * member of its four-track column. STACK tracks simply toggle themselves. */
uint64_t mute56_trigger_mask(int track, uint64_t muted_mask, uint64_t stack_mask)
{
    if (track < 0 || track >= 56) return muted_mask;
    uint64_t bit = UINT64_C(1) << track;
    if (stack_mask & bit) return muted_mask ^ bit;
    if (!(muted_mask & bit)) return muted_mask | bit;
    uint64_t peers = mute56_exclusive_off_mask(track, stack_mask);
    return (muted_mask & ~bit) | peers;
}
