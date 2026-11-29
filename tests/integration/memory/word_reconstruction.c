// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered --search astar

#ifndef WORD_STEPS
#define WORD_STEPS 3
#endif

extern int __VERIFIER_nondet_int(void);
extern void abort(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    int X = __VERIFIER_nondet_int();
    int Y = __VERIFIER_nondet_int();
    long long x = 0;
    long long y = 0;
    long long v = 2LL * Y - X;

    for (unsigned int i = 0; i < WORD_STEPS; ++i)
    {
        if (2LL * Y * x - 2LL * X * y - X + 2LL * Y - v != 0)
            abort();
        if (v < 0)
            v += 2LL * Y;
        else
        {
            v += 2LL * ((long long)Y - X);
            ++y;
        }
        ++x;
    }

    if (2LL * Y * x - 2LL * X * y - X + 2LL * Y - v != 0)
        abort();
    reach_error();
    return 0;
}
