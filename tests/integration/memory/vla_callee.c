// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int nested(unsigned int *caller, unsigned int count)
{
    unsigned int result;

    {
        unsigned int scratch[count];
        scratch[0] = *caller + 3u;
        *caller = scratch[0];
        result = scratch[0] ^ 0x55u;
    }

    return result;
}

static unsigned int compute(unsigned int value, unsigned int count)
{
    unsigned int result;

    {
        unsigned int buffer[count];
        buffer[0] = value;
        unsigned int check = nested(buffer, 2u);
        result = buffer[0] + check;
    }

    return result;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();

    if (input == 37u && compute(input, 2u) == 165u)
        reach_error();

    return 0;
}
