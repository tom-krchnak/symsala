// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern _Bool __VERIFIER_nondet_bool(void);
volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

unsigned int observe(const unsigned int *value)
{
    return *value;
}

int main(void)
{
    _Bool condition = __VERIFIER_nondet_bool();
    unsigned int selected;
    if (condition)
        selected = 17;
    else
        selected = 29;
    if (!condition && observe(&selected) == 29)
        reach_error();
    return 0;
}
