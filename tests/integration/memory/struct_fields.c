// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered
// XFAIL: lp64

extern int __VERIFIER_nondet_int(void);
extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    struct record { unsigned int tag; short delta; unsigned char code; } value;
    value.tag = __VERIFIER_nondet_uint();
    int delta = __VERIFIER_nondet_int();
    if (delta < -32768 || delta > 32767)
        return 0;
    value.delta = (short)delta;
    value.code = (unsigned char)__VERIFIER_nondet_uint();
    if (value.tag == 0x12345678u && value.delta == -19 && value.code == 0xa5u)
        reach_error();
    return 0;
}
