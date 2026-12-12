// RUN: %symsala_case --search scout:dfs,astar --source "%s" --work-dir "%t.dfs" --expect covered
// RUN: %symsala_case --search scout:greedy,astar --source "%s" --work-dir "%t.greedy" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int request = 0, acknowledge = 0;
    for (unsigned int round = 0; round < 2; ++round) {
        unsigned int next_request = __VERIFIER_nondet_uint() & 1u;
        acknowledge = request;
        request = next_request;
    }
    if (acknowledge && !request)
        reach_error();
    return 0;
}
