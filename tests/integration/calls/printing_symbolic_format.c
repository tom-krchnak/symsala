// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdio.h>

extern unsigned char __VERIFIER_nondet_uchar(void);
extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    char format[3] = { '%', (char)__VERIFIER_nondet_uchar(), 0 };
    int value = __VERIFIER_nondet_int();
    int count = printf(format, value);
    if (format[1] == 'd' && value == -101 && count == 4)
        reach_error();
    return 0;
}
