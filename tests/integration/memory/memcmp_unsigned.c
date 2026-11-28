// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char left[2] = { 128, 1 };
    unsigned char right[2] = { 127, 255 };
    if (memcmp(left, right, 2) > 0)
        reach_error();
    return 0;
}
