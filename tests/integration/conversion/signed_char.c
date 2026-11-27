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
    if (raw < -128 || raw > 127)
        return 0;
    signed char narrow = (signed char)raw;
    int wide = narrow;
    if (wide == -7)
        reach_error();
    return 0;
}
