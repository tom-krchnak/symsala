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
    int y = __VERIFIER_nondet_int();
    if (x < -16 || x > 16 || y < -16 || y > 16)
        return 0;
    if ((x == 0 || y == 0) && x + y == 7)
        reach_error();
    return 0;
}
