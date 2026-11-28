// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdbool.h>

extern unsigned char __VERIFIER_nondet_uchar(void);
extern long __VERIFIER_nondet_long(void);
extern unsigned __int128 __VERIFIER_nondet_uint128(void);
extern bool __VERIFIER_nondet_bool(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    (void)__VERIFIER_nondet_uchar();
    long a = __VERIFIER_nondet_long();
    unsigned __int128 b = __VERIFIER_nondet_uint128();
    bool c = __VERIFIER_nondet_bool();
    unsigned __int128 expected = ((unsigned __int128)1 << 100) + 37;
    if (a == -5 && b == expected && !c)
        reach_error();
    return 0;
}
