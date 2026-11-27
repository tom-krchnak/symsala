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
    unsigned int *values = malloc(2 * sizeof(*values));

    if (!values)
        return 0;

    values[0] = input;
    values[1] = input ^ 0x55u;
    unsigned int sum = values[0] + values[1];
    free(values);

    if (input == 37u && sum == 149u)
        reach_error();

    return 0;
}
