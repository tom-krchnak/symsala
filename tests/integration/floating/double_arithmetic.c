// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned long long __VERIFIER_nondet_ulonglong(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    union { unsigned long long bits; double value; } input;
    input.bits = __VERIFIER_nondet_ulonglong();
    if (input.bits != 0x3ff0000000000000ULL && input.bits != 0xbff0000000000000ULL)
        return 0;
    double computed = ((input.value + 0.5) * 2.0) / 2.0;
    double difference = input.value - 2.0;
    if (input.bits == 0x3ff0000000000000ULL && computed == 1.5 && difference == -1.0)
        reach_error();
    return 0;
}
