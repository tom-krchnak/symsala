// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdint.h>
#include <stdlib.h>

extern size_t __VERIFIER_nondet_size_t(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    size_t count = __VERIFIER_nondet_size_t();
    if (count != SIZE_MAX / 2 + 1)
        return 0;
    void *result = calloc(count, 2);
    if (!result)
        reach_error();
    free(result);
    return 0;
}
