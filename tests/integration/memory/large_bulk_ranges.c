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
    const size_t length = 65537;
    unsigned char *source = malloc(length + 2);
    unsigned char *destination = malloc(length + 2);
    if (!source || !destination)
        return 0;

    source[1] = 17;
    source[length] = 23;
    destination[0] = 91;
    destination[length + 1] = 92;
    __builtin_memcpy(destination + 1, source + 1, length);
    if (destination[1] != 17 || destination[length] != 23)
        return 0;

    __builtin_memmove(destination + 2, destination + 1, length - 1);
    if (destination[2] != 17)
        return 0;

    __builtin_memset(destination + 1, 73, length);
    unsigned char *grown = realloc(destination, length + 4);
    unsigned char *zero = calloc(length, 1);
    if (!grown || !zero)
        return 0;

    unsigned int choice = __VERIFIER_nondet_uint();
    if (choice == 42 && grown[0] == 91 && grown[length + 1] == 92 &&
        grown[1] == 73 && grown[length] == 73 &&
        zero[0] == 0 && zero[length - 1] == 0)
        reach_error();

    free(source);
    free(grown);
    free(zero);
    return 0;
}
