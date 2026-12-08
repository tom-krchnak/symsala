// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stddef.h>
#include <stdlib.h>

extern unsigned char __VERIFIER_nondet_uchar(void);
extern void __VERIFIER_nondet_memory(void *, size_t);
volatile unsigned marker;

void reach_error(void)
{
    marker = 1;
}

int main(void)
{
    unsigned char *p = malloc(4);
    if (!p)
        return 0;

    unsigned char before = __VERIFIER_nondet_uchar();
    __VERIFIER_nondet_memory(p + 1, 3);
    unsigned char first = p[1], second = p[2];
    unsigned char middle = __VERIFIER_nondet_uchar();
    __VERIFIER_nondet_memory(p + 1, 2);
    unsigned char third = p[1], fourth = p[2];
    free(p);
    unsigned char last = __VERIFIER_nondet_uchar();
    if (before == 1 && first == 17 && second == 194 && middle == 23 &&
        third == 99 && fourth == 251 && last == 42)
        reach_error();
    return 0;
}
