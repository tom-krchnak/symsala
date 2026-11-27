// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered
// XFAIL: lp64

extern unsigned int __VERIFIER_nondet_uint(void);
static unsigned int table[3] = {3u, 5u, 7u};
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int key = __VERIFIER_nondet_uint();
    if (key == 11u && table[0] + table[1] + table[2] + key == 26u)
        reach_error();
    return 0;
}
