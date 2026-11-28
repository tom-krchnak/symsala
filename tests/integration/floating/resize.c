// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned long long __VERIFIER_nondet_ulonglong(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    union { unsigned long long bits; double value; } input, widened;
    union { unsigned int bits; float value; } narrowed;
    input.bits = __VERIFIER_nondet_ulonglong();
    if (input.bits != 0x3ff0000030000000ULL && input.bits != 0x8000000000000000ULL)
        return 0;
    narrowed.value = (float)input.value;
    widened.value = (double)narrowed.value;
    if (input.bits == 0x3ff0000030000000ULL && narrowed.bits == 0x3f800002u
        && widened.bits == 0x3ff0000040000000ULL)
        reach_error();
    return 0;
}
