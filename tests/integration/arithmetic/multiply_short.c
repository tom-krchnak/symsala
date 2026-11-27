// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int raw_x = __VERIFIER_nondet_int();
    int raw_y = __VERIFIER_nondet_int();
    if (raw_x < -32768 || raw_x > 32767 || raw_y < -32768 || raw_y > 32767)
        return 0;
    short x = (short)raw_x;
    short y = (short)raw_y;
    /* Both operands promote to int; every 16-bit product fits in int32. */
    if (x == 13 && x * y == -221)
        reach_error();
    return 0;
}
