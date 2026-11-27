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
    if (((x ^ 0xa5a55a5au) & 0xffffu) == 0x1234u)
        reach_error();
    return 0;
}
