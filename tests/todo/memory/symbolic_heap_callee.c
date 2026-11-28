// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdlib.h>

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int update(unsigned char *bytes, unsigned int value)
{
    bytes[1] = (unsigned char)(value + 3u);
    return bytes[0] + bytes[1];
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();
    unsigned char *bytes = malloc(4u + (input & 3u));

    if (!bytes)
        return 0;

    bytes[0] = (unsigned char)input;
    unsigned int result = update(bytes, input);
    free(bytes);

    if (input == 42u && result == 87u)
        reach_error();

    return 0;
}
