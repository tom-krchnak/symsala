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
    unsigned char left[2] = { 1, 2 };
    unsigned char right[2] = { 1, 3 };
    size_t length = __VERIFIER_nondet_size_t();
    if (length > 2)
        return 0;
    int compared = memcmp(left, right, length);
    if (length == 2 && compared < 0)
        reach_error();
    return 0;
}
