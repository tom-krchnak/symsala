// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered \
// RUN:   --expect-generation-failure "testcase cannot replay __VERIFIER_nondet_memory"
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered \
// RUN:   --expect-generation-failure "testcase cannot replay __VERIFIER_nondet_memory"

#include <stddef.h>

extern size_t __VERIFIER_nondet_size_t(void);
extern void __VERIFIER_nondet_memory(void *, size_t);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char bytes[3] = { 11, 22, 33 };
    size_t length = __VERIFIER_nondet_size_t();
    if (length > 1)
        return 0;
    __VERIFIER_nondet_memory(bytes + 1, length);
    if (length == 1 && bytes[0] == 11 && bytes[1] == 42 && bytes[2] == 33)
        reach_error();
    return 0;
}
