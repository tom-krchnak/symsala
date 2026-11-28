// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int input = __VERIFIER_nondet_int();
    if (input != -128 && input != -127)
        return 0;
    double fractional = (double)input - 0.75;
    signed char output = (signed char)fractional;
    if (input == -128 && output == -128)
        reach_error();
    return 0;
}
