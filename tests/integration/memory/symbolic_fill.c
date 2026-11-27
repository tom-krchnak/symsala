// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char bytes[2] = { 0, 0 };
    unsigned int length = __VERIFIER_nondet_uint();
    if (length > 2)
        return 0;
    __builtin_memset(bytes, 42, length);
    if (bytes[1] == 42)
        reach_error();
    return 0;
}
