// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

static unsigned int add(unsigned int x, unsigned short y, unsigned char z)
{
    return x + y + z;
}

static unsigned int combine(unsigned int x)
{
    return add(x, 7, 2) + add(x, 1, 3);
}

int main(void)
{
    unsigned int x = __VERIFIER_nondet_uint();

    if (combine(x) == 33u)
        reach_error();

    return 0;
}
