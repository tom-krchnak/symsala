// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <string.h>

volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    void *left = 0;
    void *right = 0;
    if (memcmp(left, right, 0) == 0)
        reach_error();
    return 0;
}
