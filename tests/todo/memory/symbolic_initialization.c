// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char bytes[4];
    unsigned int input = __VERIFIER_nondet_uint();
    unsigned int index = input & 3u;
    bytes[index] = (unsigned char)input;

    if (bytes[index] == 42u)
        reach_error();

    return 0;
}
