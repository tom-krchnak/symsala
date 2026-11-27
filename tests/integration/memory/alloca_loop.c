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
    unsigned int *first = 0;
    unsigned int *last = 0;

    for (unsigned int i = 0; i < 3u; ++i)
    {
        unsigned int *value = __builtin_alloca((i + 1u) * sizeof(*value));
        *value = input + i;

        if (i == 0u)
            first = value;

        last = value;
    }

    if (*first == 42u && *last == 44u)
        reach_error();

    return 0;
}
