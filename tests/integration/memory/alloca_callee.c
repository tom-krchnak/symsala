// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int nested(unsigned int *caller, unsigned int count)
{
    unsigned int *scratch = __builtin_alloca(count * sizeof(*scratch));
    scratch[0] = *caller + 3u;
    *caller = scratch[0];

    return scratch[0] ^ 0x55u;
}

static unsigned int compute(unsigned int value, unsigned int count)
{
    unsigned int *buffer = __builtin_alloca(count * sizeof(*buffer));
    buffer[0] = value;
    unsigned int result = nested(buffer, 2u);

    return buffer[0] + result;
}

int main(void)
{
    unsigned int input = __VERIFIER_nondet_uint();

    if (input == 37u && compute(input, 2u) == 165u)
        reach_error();

    return 0;
}
