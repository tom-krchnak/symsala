// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int values[4] = {3u, 5u, 7u, 11u};
    unsigned int index = __VERIFIER_nondet_uint();

    if (index >= 4u)
        return 0;

    if (values[index] == 7u)
        reach_error();

    return 0;
}
