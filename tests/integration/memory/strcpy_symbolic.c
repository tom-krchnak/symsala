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
    char source[4] = { 'a', 'b', __VERIFIER_nondet_char(), 0 };
    char destination[5] = { 'x', 'x', 'x', 'x', 'x' };
    char *result = strcpy(destination, source);
    if (source[2] == 'c' && result == destination && destination[0] == 'a'
        && destination[1] == 'b' && destination[2] == 'c' && destination[3] == 0
        && destination[4] == 'x')
        reach_error();
    return 0;
}
