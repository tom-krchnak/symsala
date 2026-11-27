// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int stop = __VERIFIER_nondet_uint();
    if (stop != 3u)
        return 0;
    unsigned int sum = 0;
    for (unsigned int i = 0; i < 6u; ++i)
    {
        if (i == 1u)
            continue;
        if (i == stop)
            break;
        sum += i;
    }
    if (sum == 2u)
        reach_error();
    return 0;
}
