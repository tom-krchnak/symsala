// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered \
// RUN:   --expect-generation-failure "testcase cannot replay __VERIFIER_nondet_float"

extern float __VERIFIER_nondet_float(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    float value = __VERIFIER_nondet_float();
    unsigned int bits;
    __builtin_memcpy(&bits, &value, sizeof(bits));
    if (bits == 0x3f800000u)
        reach_error();
    return 0;
}
