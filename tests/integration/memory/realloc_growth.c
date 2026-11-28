// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

#include <stdlib.h>

volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char *old = malloc(4);
    if (!old)
        return 0;
    old[0] = 11;
    old[1] = 22;
    old[2] = 33;
    old[3] = 44;
    unsigned char *bytes = realloc(old, 8);
    if (!bytes)
    {
        free(old);
        return 0;
    }
    bytes[4] = 55;
    if (bytes[0] == 11 && bytes[1] == 22 && bytes[2] == 33 && bytes[3] == 44
        && bytes[4] == 55)
        reach_error();
    free(bytes);
    return 0;
}
