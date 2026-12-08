// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stddef.h>
#include <stdlib.h>

extern unsigned char __VERIFIER_nondet_uchar(void);
extern void __VERIFIER_nondet_memory(void *, size_t);
volatile unsigned marker;

void reach_error(void)
{
    marker = 1;
}

int main(void)
{
    unsigned char *buf = malloc(4);
    if (!buf)
        return 0;

    __VERIFIER_nondet_memory(buf, 4);
    unsigned char before = buf[2];
    unsigned char i = __VERIFIER_nondet_uchar();
    buf[i & 3] = 90;
    int hit = before == 43 && buf[2] == 90 && buf[(i + 2) & 3] == 17;

    for (unsigned j = 0; j < 4; ++j)
        buf[j] = 0;
    free(buf);
    if (hit)
        reach_error();
    return 0;
}
