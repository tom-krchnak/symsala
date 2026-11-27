// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

/* Exercise the common benchmark pattern without executing the error body. */
extern void __assert_fail(const char *, const char *, unsigned, const char *)
    __attribute__((noreturn));

void reach_error(void)
{
    __assert_fail("0", "defined_error.c", 7, "reach_error");
}

int main(void)
{
    unsigned plus_one = 1;
    int minus_one = -1;

    if (plus_one < minus_one)
        reach_error();

    return 0;
}
