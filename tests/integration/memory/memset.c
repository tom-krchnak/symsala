// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered
// XFAIL: lp64

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char bytes[4];
    __builtin_memset(bytes, 0x5a, sizeof bytes);
    bytes[2] = (unsigned char)__VERIFIER_nondet_uint();
    if (bytes[0] == 0x5a && bytes[1] == 0x5a && bytes[2] == 0x7e && bytes[3] == 0x5a)
        reach_error();
    return 0;
}
