// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int x = __VERIFIER_nondet_uint();
    unsigned int shift = __VERIFIER_nondet_uint();
    if (shift >= 32u)
        return 0;
    if ((x << shift) == 0x80000000u && shift == 5u && x == 0x04000000u)
        reach_error();
    return 0;
}
