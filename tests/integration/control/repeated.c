// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    for (int i = 0; i < 3; ++i)
        if (__VERIFIER_nondet_int() != i)
            return 0;
    reach_error();
    return 0;
}
