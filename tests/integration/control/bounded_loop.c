// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int bound = (__VERIFIER_nondet_uint() & 3u) + 1u;
    unsigned int sum = 0;
    for (unsigned int i = 0; i < bound; ++i)
        sum += i;
    if (bound == 4u && sum == 6u)
        reach_error();
    return 0;
}
