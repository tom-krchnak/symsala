// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned char __VERIFIER_nondet_uchar(void);
extern void abort(void);

void reach_error(void) { abort(); }

static unsigned char combine(unsigned char p, unsigned char a,
    unsigned char b, unsigned char c, unsigned char d)
{
    return p || (a && b && c && d);
}

int main(void)
{
    unsigned char x = __VERIFIER_nondet_uchar() & 31;
    unsigned char answer = combine((x & 1) * 128, ((x >> 1) & 1) * 255,
        ((x >> 2) & 1) * 2, ((x >> 3) & 1) * 3, ((x >> 4) & 1) * 127);
    if (!answer)
        return 0;

    if (x != 30)
        return 0;

    reach_error();
}
