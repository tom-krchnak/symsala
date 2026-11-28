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
    char left[3] = { 'a', 'b', 0 };
    char right[3] = { 'a', 'c', 0 };
    size_t bound = __VERIFIER_nondet_size_t();
    if (bound > 2)
        return 0;
    int compared = strncmp(left, right, bound);
    if (bound == 1 && compared == 0)
        reach_error();
    return 0;
}
