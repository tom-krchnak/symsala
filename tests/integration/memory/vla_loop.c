// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();
    unsigned int sum = 0;

    for (unsigned int i = 0; i < 3u; ++i)
    {
        unsigned int values[i + 1u];
        values[0] = input + i;
        sum += values[0];
    }

    if (input == 7u && sum == 24u)
        reach_error();

    return 0;
}
