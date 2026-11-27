// RUN: %symsala_case --source "%s" --work-dir "%t" --expect not-covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int x = __VERIFIER_nondet_uint();
    if ((x & 1u) == 0u && (x & 3u) == 3u)
        reach_error();
    return 0;
}
