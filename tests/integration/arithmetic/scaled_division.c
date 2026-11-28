// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

extern int __VERIFIER_nondet_int(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int x = __VERIFIER_nondet_int();
    if (x < -100 || x > 100)
        return 0;
    if (6 * (x / 3) == 2 * x && x == -6)
        reach_error();
    return 0;
}
