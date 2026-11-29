// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered --search astar

#include <string.h>

#ifndef FP_ROUNDS
#define FP_ROUNDS 3
#endif

extern unsigned int __VERIFIER_nondet_uint(void);
extern unsigned long long __VERIFIER_nondet_ulonglong(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

union FloatBits
{
    float value;
    unsigned int bits;
};

union DoubleBits
{
    double value;
    unsigned long long bits;
};

int main(void)
{
    union FloatBits f, f_copy, f_zero;
    union DoubleBits d, d_copy, d_zero;
    f.bits = __VERIFIER_nondet_uint();
    d.bits = __VERIFIER_nondet_ulonglong();
    if (f.bits != 0xffc00123u || d.bits != 0xfff8000000000456ull)
        return 0;

    memcpy(&f_copy, &f, sizeof(f));
    memcpy(&d_copy, &d, sizeof(d));
    f_zero.bits = f.bits & 0x80000000u;
    d_zero.bits = d.bits & 0x8000000000000000ull;
    f_zero.value *= 1.0f;
    d_zero.value *= 1.0;
    float f_value = f_copy.value;
    double d_value = d_copy.value;
    for (unsigned int i = 0; i < FP_ROUNDS; ++i)
    {
        f_value += 1.0f;
        d_value *= 1.5;
    }

    if (f_value != f_value && d_value != d_value
        && f_copy.bits == 0xffc00123u && d_copy.bits == 0xfff8000000000456ull
        && f_zero.bits == 0x80000000u && d_zero.bits == 0x8000000000000000ull)
        reach_error();
    return 0;
}
