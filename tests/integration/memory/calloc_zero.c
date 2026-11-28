// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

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
    if (count > 4)
        return 0;
    unsigned char *bytes = calloc(count, 2);
    if (!bytes)
        return 0;
    if (count == 3 && bytes[0] == 0 && bytes[5] == 0)
        reach_error();
    free(bytes);
    return 0;
}
