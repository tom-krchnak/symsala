// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;
static unsigned int updates;

void reach_error(void)
{
    error_marker = 1;
}

static void update(unsigned int *value, unsigned int step)
{
    *value += step;
    ++updates;
}

static unsigned int relay(unsigned int *value, unsigned int step)
{
    update(value, step);
    step += 1u;

    return step;
}

int main(void)
{
    unsigned int value = __VERIFIER_nondet_uint();
    unsigned int step = 3u;
    unsigned int result = relay(&value, step);

    if (value == 42u && result == 4u && step == 3u && updates == 1u)
        reach_error();

    return 0;
}
