// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();
    unsigned int result;

    {
        unsigned int count = 2u + (input & 3u);
        unsigned int values[count];
        values[0] = input;
        values[1] = input ^ 0x55u;
        result = values[0] + values[1];
    }

    if (input == 37u && result == 149u)
        reach_error();

    return 0;
}
