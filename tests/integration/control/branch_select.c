// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered
// RUN: %symsala_case --fold-branches --source "%s" --work-dir "%t/folded" --expect covered

extern _Bool __VERIFIER_nondet_bool(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    _Bool condition = __VERIFIER_nondet_bool();
    unsigned int selected;
    if (condition)
        selected = 0x12345678u;
    else
        selected = 0x76543210u;
    if (condition && selected == 0x12345678u)
        reach_error();
    return 0;
}
