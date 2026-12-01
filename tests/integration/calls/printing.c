// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <limits.h>
#include <stdio.h>

extern unsigned int __VERIFIER_nondet_uint(void);
extern unsigned char __VERIFIER_nondet_uchar(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();
    char text[3] = { 'o', (char)__VERIFIER_nondet_uchar(), 0 };
    volatile int minimum = INT_MIN;
    puts("line");
    if (puts("again") < 0)
        return 0;
    int count = printf("v=%d/%i %% %s\n", minimum, -7, text);
    if (count == 22 && input == 17 && text[1] == 'k')
        reach_error();
    return 0;
}
