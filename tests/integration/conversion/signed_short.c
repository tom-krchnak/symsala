// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int raw = __VERIFIER_nondet_int();
    if (raw < -32768 || raw > 32767)
        return 0;
    short narrow = (short)raw;
    int wide = narrow;
    if (wide < 0 && wide == -1234)
        reach_error();
    return 0;
}
