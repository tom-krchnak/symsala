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
    if ((x & 0xffu) == 0xa5u && (x | 0xffff0000u) == 0xffff12a5u)
        reach_error();
    return 0;
}
