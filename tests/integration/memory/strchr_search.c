// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    char text[4] = { 'a', 'b', 'a', 0 };
    int character = __VERIFIER_nondet_int();
    if (character != 0x161)
        return 0;
    char *first = strchr(text, character);
    char *last = strrchr(text, character);
    if (first == text && last == text + 2 && strchr(text, 0) == text + 3)
        reach_error();
    return 0;
}
