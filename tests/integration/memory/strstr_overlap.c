// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

extern char __VERIFIER_nondet_char(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    char text[6] = { 'a', 'a', 'a', 'a', 'b', 0 };
    text[0] = __VERIFIER_nondet_char();
    if (text[0] != 'a')
        return 0;
    char *found = strstr(text, "aab");
    if (found == text + 2)
        reach_error();
    return 0;
}
