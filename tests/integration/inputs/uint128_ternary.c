// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned __int128 __VERIFIER_nondet_uint128(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned int state = 0;
    for (unsigned int i = 0; i < 3; ++i)
    {
        unsigned __int128 value = __VERIFIER_nondet_uint128();
        unsigned int high = (unsigned int)(value >> 64);
        unsigned int low = (unsigned int)value;
        state = (high & 1u) ? (low ^ state) : (low | state);
    }
    if (state == 0x3210u)
        reach_error();
    return 0;
}
