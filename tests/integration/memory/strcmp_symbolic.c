// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

#include <string.h>

extern char __VERIFIER_nondet_char(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    char text[2] = { __VERIFIER_nondet_char(), 0 };
    int compared = strcmp(text, "b");
    if (text[0] == 'a' && compared < 0)
        reach_error();
    return 0;
}
