// RUN: %symsala_case --source "%s" --work-dir "%t" --expect not-covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int value = __VERIFIER_nondet_uint();
    unsigned int *alias = &value;
    *alias = 42u;
    if (value != 42u)
        reach_error();
    return 0;
}
