// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <limits.h>
#include <stdint.h>
#include <stddef.h>

extern long __VERIFIER_nondet_long(void);
extern unsigned long __VERIFIER_nondet_ulong(void);
extern size_t __VERIFIER_nondet_size_t(void);
extern unsigned long long __VERIFIER_nondet_ulonglong(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    long a = __VERIFIER_nondet_long();
    unsigned long b = __VERIFIER_nondet_ulong();
    size_t c = __VERIFIER_nondet_size_t();
    unsigned long long d = __VERIFIER_nondet_ulonglong();
    if (a == LONG_MIN && b == ULONG_MAX && c == SIZE_MAX && d == ULLONG_MAX)
        reach_error();
    return 0;
}
