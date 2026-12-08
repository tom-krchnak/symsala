// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdlib.h>
#include <string.h>

extern unsigned char __VERIFIER_nondet_uchar(void);
volatile unsigned marker;

void reach_error(void)
{
    marker = 1;
}

int main(void)
{
    unsigned char *buf = calloc(66, 1);
    if (!buf)
        return 0;

    unsigned i = __VERIFIER_nondet_uchar() & 63;
    unsigned j = __VERIFIER_nondet_uchar() & 63;
    buf[i] = 77;
    unsigned direct = buf[29];
    unsigned indirect = buf[j];
    unsigned char saved[3];
    memcpy(saved, buf + 28, sizeof(saved));
    buf[29] = 0;
    free(buf);

    if (direct == 77 && indirect == 77 && saved[0] == 0 && saved[1] == 77 && saved[2] == 0)
        reach_error();
    return 0;
}
