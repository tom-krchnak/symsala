// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect not-covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect not-covered

extern void __assert_fail(const char *, const char *, unsigned int, const char *);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    __assert_fail("false", "assert_fail.c", 1, "main");
    reach_error();
    return 0;
}
