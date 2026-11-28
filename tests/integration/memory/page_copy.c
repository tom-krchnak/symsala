// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

extern unsigned char __VERIFIER_nondet_uchar(void);
volatile unsigned int error_marker;
unsigned char source[768];
unsigned char destination[768];

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char input = __VERIFIER_nondet_uchar();
    source[0] = 13;
    source[511] = input;
    memcpy(destination, source, sizeof(source));
    memmove(destination + 256, destination, 512);
    destination[256] = 29;
    if (input == 17 && destination[0] == 13 && destination[256] == 29
        && destination[767] == 17 && source[0] == 13 && source[511] == 17)
        reach_error();
    return 0;
}
