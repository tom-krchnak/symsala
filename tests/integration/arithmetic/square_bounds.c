// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern char __VERIFIER_nondet_char(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    signed char input = __VERIFIER_nondet_char();
    int shifted = (int)input + 5;
    if (shifted * shifted <= 9 && input == -7)
        reach_error();
    return 0;
}
