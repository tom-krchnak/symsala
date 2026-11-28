// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char bytes[3] = { 11, 22, 33 };
    unsigned int index = __VERIFIER_nondet_uint();
    if (index != 1)
        return 0;

    bytes[index] = 42;

    if (bytes[0] == 11 && bytes[1] == 42 && bytes[2] == 33)
        reach_error();
    return 0;
}
