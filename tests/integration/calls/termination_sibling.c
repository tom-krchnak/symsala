// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

#include <stdlib.h>

extern unsigned int __VERIFIER_nondet_uint(void);
extern void __assert_fail(const char *, const char *, unsigned int, const char *);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int choice = __VERIFIER_nondet_uint();
    if (choice == 0)
        abort();
    if (choice == 1)
        __assert_fail("false", "termination_sibling.c", 1, "main");
    if (choice == 2)
        exit(7);
    reach_error();
    return 0;
}
