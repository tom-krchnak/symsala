// RUN: %symsala_case --search astar --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
extern void abort(void);

void reach_error(void) { abort(); }

int main(void)
{
    unsigned int previous = 0;
    for (;;) {
        unsigned int input = __VERIFIER_nondet_uint() & 1u;
        if (previous != input)
            reach_error();
        if (input)
            abort();
        previous = 1;
    }
}
