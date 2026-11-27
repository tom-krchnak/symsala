// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern int __VERIFIER_nondet_int(void);
extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int x = __VERIFIER_nondet_int();
    unsigned int y = __VERIFIER_nondet_uint();
    /* The usual arithmetic conversions make -1 unsigned in y < x. */
    if (x == -1 && y == 1u && y < x)
        reach_error();
    return 0;
}
