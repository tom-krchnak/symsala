// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered \
// RUN:   --expect-generation-failure "testcase cannot replay __VERIFIER_nondet_memory"

#include <stddef.h>

extern void __VERIFIER_nondet_memory(void *, size_t);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    __VERIFIER_nondet_memory((void *)0, 0);
    reach_error();
    return 0;
}
