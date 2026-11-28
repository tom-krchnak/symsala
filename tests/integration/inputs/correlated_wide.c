// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

extern unsigned long long __VERIFIER_nondet_ulonglong(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned long long first = __VERIFIER_nondet_ulonglong();
    unsigned long long second = __VERIFIER_nondet_ulonglong();
    if (first > 0x8000000000000000ULL && second == first + 1)
        reach_error();
    return 0;
}
