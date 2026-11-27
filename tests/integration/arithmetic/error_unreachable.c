// RUN: %symsala_case --source "%s" --work-dir "%t" --expect not-covered

extern void reach_error(void);

int main(void)
{
    volatile unsigned value = 17;

    if (value / 5 != 3 || value % 5 != 2)
        reach_error();

    return 0;
}
