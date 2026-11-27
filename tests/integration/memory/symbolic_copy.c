// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char source[2] = { 17, 42 };
    unsigned char destination = 0;
    unsigned int index = __VERIFIER_nondet_uint();
    if (index >= 2)
        return 0;
    __builtin_memcpy(&destination, source + index, 1);
    if (destination == 42)
        reach_error();
    return 0;
}
