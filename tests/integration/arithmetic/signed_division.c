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
    if (x < -100 || x > 100)
        return 0;
    if (x / 7 == -5 && x % 7 == -3)
        reach_error();
    return 0;
}
