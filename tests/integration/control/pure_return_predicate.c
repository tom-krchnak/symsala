// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

extern unsigned char __VERIFIER_nondet_uchar(void);
extern void abort(void);

void reach_error(void) { abort(); }

struct Config { unsigned char early, key, shift, build, flags; } config;

static unsigned char valid(const struct Config *p)
{
    unsigned char key_ok = (p->key == 2) && ((1u << p->shift) == 8);
    unsigned char build_ok = (p->build == 128) || (p->build == 129);
    unsigned char flags_ok = (p->flags & 3) == 3;

    return p->early || (key_ok && build_ok && flags_ok);
}

int main(void)
{
    unsigned char x = __VERIFIER_nondet_uchar() & 31;
    config.early = !(x & 1);
    config.key = ((x >> 1) & 1) * 2;
    config.shift = ((x >> 2) & 1) * 3;
    config.build = ((x >> 3) & 1) * 128;
    config.flags = ((x >> 4) & 1) * 255;
    if (!valid(&config))
        return 0;

    if (x != 31)
        return 0;

    reach_error();
}
