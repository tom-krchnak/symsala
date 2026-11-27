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
    /* Keep the polynomial within the defined signed-arithmetic range. */
    if (x < -16 || x > 16)
        return 0;
    if (x * x - 6 * x + 8 == 0)
        reach_error();
    return 0;
}
