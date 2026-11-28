// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int values[4] = {0u, 0u, 0u, 0u};
    unsigned int input = __VERIFIER_nondet_uint();
    unsigned int index = input & 3u;
    values[index] = input;

    if (values[0] == 0u && values[2] == 42u)
        reach_error();

    return 0;
}
