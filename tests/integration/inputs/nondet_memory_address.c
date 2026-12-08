// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stddef.h>

extern unsigned char __VERIFIER_nondet_uchar(void);
extern void __VERIFIER_nondet_memory(void *, size_t);
volatile unsigned marker;

void reach_error(void)
{
    marker = 1;
}

static unsigned char buffer[2];

int main(void)
{
    unsigned char index = __VERIFIER_nondet_uchar();
    if (index != 1)
        return 0;
    __VERIFIER_nondet_memory(buffer + index, 1);
    if (buffer[1] == 230)
        reach_error();
    return 0;
}
