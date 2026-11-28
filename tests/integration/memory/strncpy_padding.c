// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

extern size_t __VERIFIER_nondet_size_t(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    char source[2] = { 'a', 0 };
    char destination[5] = { 'x', 'x', 'x', 'x', 'x' };
    size_t bound = __VERIFIER_nondet_size_t();
    if (bound > 4)
        return 0;
    char *result = strncpy(destination, source, bound);
    if (bound == 4 && result == destination && destination[0] == 'a'
        && destination[1] == 0 && destination[2] == 0 && destination[3] == 0
        && destination[4] == 'x')
        reach_error();
    return 0;
}
