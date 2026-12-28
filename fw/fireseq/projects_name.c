#include "projects_name.h"

#include <stdio.h>

static const char *const words[] = {
    "DRIFT", "PULSE", "DUSK", "ECHO", "GROOVE", "MIST", "PHASE", "EMBER",
    "FLUX", "VAPOR", "SHIFT", "NOIR", "BLOOM", "GLIDE", "TRACE", "NOVA",
    "DREAM", "SABLE", "RHYTHM", "WAVE", "LOOP", "STONE", "LUNAR", "MOTION",
    "HUSH", "SPARK", "FIELD", "CLOUD", "TONE", "AFTER", "SPACE", "FRAME"
};
#define WORD_COUNT ((unsigned)(sizeof words / sizeof words[0]))

static unsigned month_days(unsigned year, unsigned month)
{
    static const uint8_t days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month < 1u || month > 12u) return 31u;
    if (month == 2u && (year % 4u) == 0u) return 29u;
    return days[month - 1u];
}

void projects_name_defaults(projects_name_state_t *s)
{
    if (!s) return;
    s->year = 26u; s->month = 12u; s->day = 28u; s->word = 0u;
}

unsigned projects_name_word_count(void) { return WORD_COUNT; }

const char *projects_name_word(unsigned index)
{
    return index < WORD_COUNT ? words[index] : words[0];
}

void projects_name_adjust_date(projects_name_state_t *s, unsigned field, int delta)
{
    if (!s || !delta || field > 2u) return;
    int v = field == 0u ? s->year : field == 1u ? s->month : s->day;
    int lo = field == 0u ? 0 : 1;
    int hi = field == 0u ? 99 : field == 1u ? 12 : (int)month_days(s->year, s->month);
    v += delta > 0 ? 1 : -1;
    if (v < lo) v = hi;
    if (v > hi) v = lo;
    if (field == 0u) s->year = (uint8_t)v;
    else if (field == 1u) s->month = (uint8_t)v;
    else s->day = (uint8_t)v;
    if (s->day > month_days(s->year, s->month))
        s->day = (uint8_t)month_days(s->year, s->month);
}

void projects_name_adjust_word(projects_name_state_t *s, int delta)
{
    if (!s || !delta) return;
    int n = (int)s->word + (delta > 0 ? 1 : -1);
    if (n < 0) n = (int)WORD_COUNT - 1;
    if (n >= (int)WORD_COUNT) n = 0;
    s->word = (uint8_t)n;
}

bool projects_name_format(const projects_name_state_t *s, char out[PROJECT_NAME_LENGTH + 1u])
{
    if (!s || !out || s->year > 99u || s->month < 1u || s->month > 12u ||
        s->day < 1u || s->day > month_days(s->year, s->month) || s->word >= WORD_COUNT)
        return false;
    (void)snprintf(out, PROJECT_NAME_LENGTH + 1u, "%02u%02u%02u-%s",
                   (unsigned)s->year, (unsigned)s->month, (unsigned)s->day, words[s->word]);
    return true;
}
