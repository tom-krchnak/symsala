// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

extern char __VERIFIER_nondet_char(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    char source[3] = { __VERIFIER_nondet_char(), 'b', 'c' };
    char destination[3] = { 'x', 'x', 'x' };
    char *result = strncpy(destination, source, 2);
    if (source[0] == 'a' && result == destination && destination[0] == 'a'
        && destination[1] == 'b' && destination[2] == 'x')
        reach_error();
    return 0;
}
