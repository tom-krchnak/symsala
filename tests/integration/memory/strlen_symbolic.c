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
    char text[3] = { __VERIFIER_nondet_char(), 'a', 0 };
    size_t length = strlen(text);
    if (text[0] == 'x' && length == 2)
        reach_error();
    return 0;
}
