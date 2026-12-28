#ifndef PROJECTS_NAME_H
#define PROJECTS_NAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROJECT_NAME_WORD_MAX 5u
#define PROJECT_NAME_LENGTH 12u

typedef struct {
    uint8_t year;   /* 0..99 */
    uint8_t month;  /* 1..12 */
    uint8_t day;    /* valid for month/year */
    uint8_t word;   /* index in the built-in word list */
} projects_name_state_t;

void projects_name_defaults(projects_name_state_t *state);
unsigned projects_name_word_count(void);
const char *projects_name_word(unsigned index);
void projects_name_adjust_date(projects_name_state_t *state, unsigned field, int delta);
void projects_name_adjust_word(projects_name_state_t *state, int delta);
bool projects_name_format(const projects_name_state_t *state, char out[PROJECT_NAME_LENGTH + 1u]);

#endif
