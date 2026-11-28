// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned __int128 __VERIFIER_nondet_uint128(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned __int128 value = __VERIFIER_nondet_uint128();
    if (value == ~(unsigned __int128)0)
        reach_error();
    return 0;
}
