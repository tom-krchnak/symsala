// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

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
    if (input.bits != 0x7fc00001u && input.bits != 0x3f800000u)
        return 0;
    if (input.bits == 0x7fc00001u && input.value != 0.0f
        && !__builtin_islessgreater(input.value, 0.0f)
        && __builtin_isunordered(input.value, 0.0f))
        reach_error();
    return 0;
}
