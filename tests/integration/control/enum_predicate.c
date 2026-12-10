// RUN: %symsala_case --source "%s" --work-dir "%t/dfs" --expect covered
// RUN: %symsala_case --search astar --source "%s" --work-dir "%t/astar" --expect covered

extern unsigned char __VERIFIER_nondet_uchar(void);
extern void abort(void);

void reach_error(void) { abort(); }

struct State { unsigned char value; } state;

static unsigned char accepted(const struct State *p)
{
    return p->value == 3 || p->value == 9 || p->value == 15;
}

int main(void)
{
    state.value = __VERIFIER_nondet_uchar();
    if (!accepted(&state))
        return 0;

    if (state.value != 15)
        return 0;

    reach_error();
}
