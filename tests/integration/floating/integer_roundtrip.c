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
    int input = __VERIFIER_nondet_int();
    if (input != 16777219 && input != -16777219)
        return 0;
    float rounded = (float)input;
    int output = (int)rounded;
    if (input == 16777219 && output == 16777220)
        reach_error();
    return 0;
}
