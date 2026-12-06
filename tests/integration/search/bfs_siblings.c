// RUN: %symsala_case --search bfs --source "%s" --work-dir "%t" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned marker;

__attribute__((noinline)) void reach_error(void)
{
    marker = 1;
}

int main(void)
{
    // The looping sibling must not starve the shallow target.
    if (__VERIFIER_nondet_int() == 7)
        reach_error();
    else
        for (;;)
            ++marker;
    return 0;
}
