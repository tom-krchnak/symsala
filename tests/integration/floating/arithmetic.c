// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    union { unsigned int bits; float value; } input;
    input.bits = __VERIFIER_nondet_uint();
    if (input.bits != 0x3f800000u && input.bits != 0xbf800000u)
        return 0;
    float added = input.value + 0.5f;
    float multiplied = added * 2.0f;
    float divided = multiplied / 2.0f;
    float subtracted = input.value - 2.0f;
    if (input.bits == 0x3f800000u && divided == 1.5f && subtracted == -1.0f)
        reach_error();
    return 0;
}
