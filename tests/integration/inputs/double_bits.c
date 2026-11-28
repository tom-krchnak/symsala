// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered \
// RUN:   --expect-generation-failure "testcase cannot replay __VERIFIER_nondet_double"

extern double __VERIFIER_nondet_double(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    double value = __VERIFIER_nondet_double();
    unsigned long long bits;
    __builtin_memcpy(&bits, &value, sizeof(bits));
    if (bits == 0x8000000000000000ULL)
        reach_error();
    return 0;
}
