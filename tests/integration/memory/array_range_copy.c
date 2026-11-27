// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char bytes[2] = { 10, 20 };
    unsigned int index = __VERIFIER_nondet_uint();
    if (index >= 2)
        return 0;

    // A symbolic load promotes storage before the concrete range copy.
    unsigned char selected = bytes[index];
    __builtin_memmove(bytes + 1, bytes, 1);
    if (selected == 20 && bytes[1] == 10)
        reach_error();

    return 0;
}
