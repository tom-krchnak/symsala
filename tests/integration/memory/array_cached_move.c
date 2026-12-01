// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char bytes[32];
    for (unsigned i = 0; i < 32; ++i)
        bytes[i] = i + 1;

    unsigned int index = __VERIFIER_nondet_uint() & 31u;
    // Promote storage before copying an overlapping concrete range.
    unsigned char selected = bytes[index];
    memmove(bytes + 1, bytes, 24);

    if (index == 23 && selected == 24 && bytes[0] == 1 && bytes[1] == 1
        && bytes[24] == 24 && bytes[25] == 26)
        reach_error();
    return 0;
}
