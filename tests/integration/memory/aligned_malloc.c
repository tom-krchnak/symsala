// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered
// RUN: grep -F '"ALIGNED_MALLOC"' "%t/input.raw.json"
// RUN: grep -F '"ALIGNED_MALLOC"' "%t/input.json"
// RUN: grep -F '"MALLOC"' "%t/input.json"

#include <stdint.h>
#include <stdlib.h>

volatile size_t page = 4096;
volatile unsigned marker;

void reach_error(void)
{
    marker = 1;
}

int main(void)
{
    unsigned char *ordinary = malloc(1);
    unsigned char *p = aligned_alloc(page, 8192);
    if (!ordinary || !p || (uintptr_t)p % page != 0)
        return 1;

    *ordinary = 42;
    p[8191] = *ordinary;
    unsigned char last = p[8191];
    free(p);
    free(ordinary);
    if (last == 42)
        reach_error();
    return last != 42;
}
