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
    if (input > 1)
        return 0;
    double fractional = (double)input - 0.75;
    unsigned int output = (unsigned int)fractional;
    if (input == 0 && output == 0)
        reach_error();
    return 0;
}
