// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int odd(unsigned int n);

static unsigned int even(unsigned int n)
{
    if (n == 0u)
        return 1u;

    return odd(n - 1u);
}

static unsigned int odd(unsigned int n)
{
    if (n == 0u)
        return 0u;

    return even(n - 1u);
}

int main(void)
{
    unsigned int n = __VERIFIER_nondet_uint();

    if (n > 6u)
        return 0;

    if (odd(n) && n == 5u)
        reach_error();

    return 0;
}
