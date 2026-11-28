// RUN: %symsala_case --search astar --source "%s" --work-dir "%t" \
// RUN:   --expect covered --target fail_here

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void fail_here(void)
{
    error_marker = 1;
}

static void check(unsigned int value)
{
    if (value == 42u)
        fail_here();
}

int main(void)
{
    check(__VERIFIER_nondet_uint());
    return 0;
}
