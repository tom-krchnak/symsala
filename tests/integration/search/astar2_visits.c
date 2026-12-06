// RUN: %symsala_case --search astar2 --target observed --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
static volatile unsigned int counter;

__attribute__((noinline)) void observed(void)
{
    counter = 0u;
}

__attribute__((noinline)) static void advance(void)
{
    counter += 2u;
}

int main(void)
{
    unsigned int rounds = __VERIFIER_nondet_uint();
    if (rounds > 6u)
        return 0;

    counter = 1u;
    for (unsigned int i = 0; i < rounds; ++i)
        advance();
    if (counter == 11u)
        observed();
    return 0;
}
