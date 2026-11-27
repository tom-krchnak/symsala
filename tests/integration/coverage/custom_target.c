// RUN: %symsala_case --source "%s" --work-dir "%t" --target custom_error --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void custom_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int x = __VERIFIER_nondet_uint();
    if (x == 123u)
        custom_error();
    return 0;
}
