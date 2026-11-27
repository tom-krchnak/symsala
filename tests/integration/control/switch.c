// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int x = __VERIFIER_nondet_int();
    int value;
    switch (x)
    {
        case 3: value = 11; break;
        case 7: value = 42; break;
        case 11: value = 19; break;
        default: value = 0; break;
    }
    if (value == 42)
        reach_error();
    return 0;
}
