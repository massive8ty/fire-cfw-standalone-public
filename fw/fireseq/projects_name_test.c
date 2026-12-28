#include "projects_name.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    projects_name_state_t s;
    char name[PROJECT_NAME_LENGTH + 1u];
    projects_name_defaults(&s);
    assert(s.year == 26 && s.month == 12 && s.day == 28);
    assert(projects_name_format(&s, name));
    assert(strcmp(name, "261228-DRIFT") == 0);
    assert(projects_name_word_count() >= 16);
    for (unsigned i = 0; i < projects_name_word_count(); ++i)
        assert(strlen(projects_name_word(i)) <= PROJECT_NAME_WORD_MAX);
    projects_name_adjust_date(&s, 1, 1);
    assert(s.month == 1 && s.day == 28);
    projects_name_adjust_date(&s, 2, 1);
    assert(s.day == 29);
    s.year = 25; s.month = 2; s.day = 28;
    projects_name_adjust_date(&s, 2, 1);
    assert(s.day == 1);
    projects_name_adjust_word(&s, -1);
    assert(s.word == projects_name_word_count() - 1);
    assert(projects_name_format(&s, name));
    assert(strlen(name) <= PROJECT_NAME_LENGTH);
    puts("projects name: ok");
    return 0;
}
