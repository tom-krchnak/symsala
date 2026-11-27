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
    for (unsigned int i = 0; i < 4; ++i)
        bytes[i] = (unsigned char)__VERIFIER_nondet_uint();
    if (bytes[0] == 't' && bytes[1] == 'e' && bytes[2] == 's' && bytes[3] == 't')
        reach_error();
    return 0;
}
