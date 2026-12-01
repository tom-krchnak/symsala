// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <limits.h>

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    volatile long long left = -101;
    volatile long long right = 7;
    volatile long long minimum = LLONG_MIN;
    volatile long long three = 3;
    volatile unsigned long long maximum = ULLONG_MAX;
    volatile signed char narrow = -37;
    volatile unsigned long long wide = 0x123456789abcdef0ULL;

    if (left / right == -14 && left % right == -3
        && minimum / three == -3074457345618258602LL && minimum % three == -2
        && maximum / 3 == 6148914691236517205ULL && maximum % 3 == 0
        && minimum < left && left <= right && right > left && right >= narrow
        && (long long)narrow == -37 && (unsigned char)wide == 0xf0
        && __VERIFIER_nondet_uint() == 17)
        reach_error();
    return 0;
}
