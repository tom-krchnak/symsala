// RUN: %symsala_case --search astar --source "%s" --work-dir "%t" --expect covered
// RUN: %if linux %{ %symsala --verbose --property "%S/../coverage-error-call.prp" \
// RUN:   --output-dir "%t/probe" "%t/input.json" | grep -Fx 'Finite input: confirmed (2 typed inputs)' %}

extern int __VERIFIER_nondet_int(void);
volatile int observed;

void reach_error(void)
{
    observed = 1;
}

static int advance(int previous, int command)
{
    if (previous == -17 && command == 41)
        reach_error();
    return command;
}

int main(void)
{
    int previous = 0;
    for (;;) {
        int command = __VERIFIER_nondet_int();
        if (command != -17 && command != 41)
            return 0;
        previous = advance(previous, command);
    }
}
