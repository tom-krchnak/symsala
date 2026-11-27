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
    bytes[0] = (unsigned char)__VERIFIER_nondet_uint();
    bytes[1] = (unsigned char)__VERIFIER_nondet_uint();
    bytes[2] = (unsigned char)__VERIFIER_nondet_uint();
    bytes[3] = 0;
    __builtin_memmove(bytes + 1, bytes, 3);
    if (bytes[1] == 'a' && bytes[2] == 'b' && bytes[3] == 'c')
        reach_error();
    return 0;
}
