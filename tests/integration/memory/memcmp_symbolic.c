// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

#include <string.h>

extern unsigned short __VERIFIER_nondet_ushort(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned short value = __VERIFIER_nondet_ushort();
    unsigned char right[2] = { 0x78, 0x56 };
    int compared = memcmp(&value, right, 2);
    if (value == 0x1234 && compared < 0)
        reach_error();
    return 0;
}
