// RUN: %symsala_case --finite-input --search astar --source "%s" --work-dir "%t" --expect covered
// RUN: %if linux %{ %symsala --finite-input --verbose --property "%S/../coverage-error-call.prp" \
// RUN:   --output-dir "%t/probe" "%t/input.json" | grep -Fx 'Finite input: confirmed (2 typed inputs)' %}
// RUN: %if linux %{ %symsala --testcomp --verbose --property "%S/../coverage-error-call.prp" \
// RUN:   --output-dir "%t/profile" "%t/input.json" | grep -Fx 'Finite input: confirmed (2 typed inputs)' %}
// RUN: %symsala_case --testcomp --source "%s" --work-dir "%t/testcomp" --expect covered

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
