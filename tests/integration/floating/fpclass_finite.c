// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern float __VERIFIER_nondet_float(void);
extern double __VERIFIER_nondet_double(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    float single = __VERIFIER_nondet_float();
    double twice = __VERIFIER_nondet_double();
    unsigned int raw_single;
    unsigned long long raw_twice;
    __builtin_memcpy(&raw_single, &single, sizeof(raw_single));
    __builtin_memcpy(&raw_twice, &twice, sizeof(raw_twice));

    if (__builtin_isfpclass(single, 32) && __builtin_isfpclass(twice, 128)
        && !__builtin_isfpclass(single, 64) && !__builtin_isfpclass(twice, 256)
        && raw_single == 0x80000000u && raw_twice == 1)
        reach_error();
    return 0;
}
