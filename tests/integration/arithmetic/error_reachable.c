// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    volatile unsigned value = 17;

    if (value / 5 == 3 && value % 5 == 2)
        reach_error();

    return 0;
}
