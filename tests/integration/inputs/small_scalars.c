// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdbool.h>

extern char __VERIFIER_nondet_char(void);
extern unsigned char __VERIFIER_nondet_uchar(void);
extern bool __VERIFIER_nondet_bool(void);
extern short __VERIFIER_nondet_short(void);
extern unsigned short __VERIFIER_nondet_ushort(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    char a = __VERIFIER_nondet_char();
    unsigned char b = __VERIFIER_nondet_uchar();
    bool c = __VERIFIER_nondet_bool();
    short d = __VERIFIER_nondet_short();
    unsigned short e = __VERIFIER_nondet_ushort();
    if (a == -128 && b == 255 && c && d == -32768 && e == 65535)
        reach_error();
    return 0;
}
