// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    union { unsigned int bits; float value; } input, negated;
    input.bits = __VERIFIER_nondet_uint();
    if (input.bits != 0x7f800123u && input.bits != 0x80000000u)
        return 0;
    negated.value = -input.value;
    if (input.bits == 0x7f800123u && negated.bits == 0xff800123u
        && input.value != input.value && !(input.value < input.value))
        reach_error();
    return 0;
}
