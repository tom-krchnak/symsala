// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect not-covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect not-covered

#include <stdlib.h>

volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

void stop(void)
{
    exit(7);
}

int main(void)
{
    stop();
    reach_error();
    return 0;
}
