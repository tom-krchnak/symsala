// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int factorial(unsigned int n)
{
    if (n == 0u)
        return 1u;

    return n * factorial(n - 1u);
}

int main(void)
{
    unsigned int n = __VERIFIER_nondet_uint();

    if (n > 5u)
        return 0;

    if (factorial(n) == 120u)
        reach_error();

    return 0;
}
