// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered
// RUN: %symsala_case --source "%s" --work-dir "%t-astar" --expect covered --search astar

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;
unsigned int values[64];

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int increment(unsigned int value)
{
    return value + 1;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();
    if (input != 17)
        return 0;

    unsigned int sum = 0;
    for (unsigned int i = 0; i < 64; ++i)
    {
        values[i] = increment(input + i) - 1;
        sum += values[i];
    }

    if (sum == 3104)
        reach_error();
    return 0;
}
