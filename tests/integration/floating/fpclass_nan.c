// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
extern unsigned long long __VERIFIER_nondet_ulonglong(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    union { unsigned int bits; float value; } single;
    union { unsigned long long bits; double value; } twice;
    single.bits = __VERIFIER_nondet_uint();
    twice.bits = __VERIFIER_nondet_ulonglong();

    // Integer inputs preserve signaling NaN payloads in native replay.
    if (__builtin_isfpclass(single.value, 1) && __builtin_isfpclass(twice.value, 1)
        && !__builtin_isfpclass(single.value, 2) && !__builtin_isfpclass(twice.value, 2)
        && single.bits == 0xff800001u && twice.bits == 0x7ff0000000000001ULL)
        reach_error();
    return 0;
}
