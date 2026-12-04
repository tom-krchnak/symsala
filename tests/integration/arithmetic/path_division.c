// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned __VERIFIER_nondet_uint(void);
volatile unsigned marker;

__attribute__((noinline)) void reach_error(void)
{
    marker = 1;
}

int main(void)
{
    unsigned n = __VERIFIER_nondet_uint();
    if (n == 0 || n > 10)
        return 0;

    unsigned quotient = 13 / n;
    unsigned remainder = 13 % n;
    if (n == 2 && quotient == 6 && remainder == 1)
        reach_error();
    return 0;
}
