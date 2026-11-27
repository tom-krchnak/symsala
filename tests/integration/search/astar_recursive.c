// RUN: %symsala_case --search astar --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int sum(unsigned int n)
{
    if (n == 0u)
        return 0u;

    return n + sum(n - 1u);
}

int main(void)
{
    unsigned int n = __VERIFIER_nondet_uint();

    if (n > 4u)
        return 0;

    if (sum(n) == 6u)
        reach_error();

    return 0;
}
