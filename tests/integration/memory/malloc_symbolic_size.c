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
    size_t size = 4u + (input & 3u);
    unsigned char *bytes = malloc(size);

    if (!bytes)
        return 0;

    bytes[0] = (unsigned char)input;
    bytes[3] = 17u;
    unsigned int result = bytes[0] + bytes[3];
    free(bytes);

    if (result == 59u && size == 6u)
        reach_error();

    return 0;
}
