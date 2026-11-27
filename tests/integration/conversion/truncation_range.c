// RUN: %symsala_case --source "%s" --work-dir "%t" --expect not-covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char narrow = (unsigned char)__VERIFIER_nondet_uint();
    if ((unsigned int)narrow > 255u)
        reach_error();
    return 0;
}
