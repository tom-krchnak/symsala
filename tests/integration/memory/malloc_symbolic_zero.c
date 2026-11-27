// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdlib.h>

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();
    size_t size = 1u + (input & 1u);
    unsigned char *bytes = malloc(size);
    if (!bytes)
        return 0;

    // Exercise allocation followed by initialization over its symbolic extent.
    __builtin_memset(bytes, 0, size);
    unsigned int value = bytes[0];
    free(bytes);
    if (value == 0 && size == 2)
        reach_error();
    return 0;
}
