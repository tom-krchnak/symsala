// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int last = 0;
    for (unsigned i = 0; i < 130; ++i)
        last = __VERIFIER_nondet_int();

    const int choice = __VERIFIER_nondet_int();
    if (choice == 0)
    {
        const int tail = __VERIFIER_nondet_int();
        if (last == 41 && tail == 42)
            reach_error();
    }
    else
    {
        const int tail = __VERIFIER_nondet_int();
        if (last == 43 && tail == 44)
            reach_error();
    }
    return 0;
}
