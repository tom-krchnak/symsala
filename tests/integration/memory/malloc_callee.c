// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdlib.h>

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int *create(unsigned int value)
{
    unsigned int *result = malloc(sizeof(*result));

    if (result)
        *result = value + 3u;

    return result;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();
    unsigned int *value = create(input);

    if (!value)
        return 0;

    unsigned int observed = *value;
    free(value);

    if (observed == 42u)
        reach_error();

    return 0;
}
