// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

#include <stdlib.h>

extern size_t __VERIFIER_nondet_size_t(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    size_t size = __VERIFIER_nondet_size_t();
    if (size < 1 || size > 4)
        return 0;
    unsigned char *old = malloc(2);
    if (!old)
        return 0;
    old[0] = 7;
    old[1] = 9;
    unsigned char *bytes = realloc(old, size);
    if (!bytes)
    {
        free(old);
        return 0;
    }
    if (size == 3 && bytes[0] == 7 && bytes[1] == 9)
    {
        bytes[2] = 11;
        reach_error();
    }
    free(bytes);
    return 0;
}
