// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

volatile unsigned int error_marker;
volatile int touched;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

// Falling off the end of a non-void C function is not undefined merely because
// it returns: the caller must use the missing return value (C11 6.9.1p12).
__attribute__((noinline)) int touch(int value)
{
    touched = value;
}

int main(void)
{
    touch(42);
    if (touched == 42)
        reach_error();
    return !error_marker;
}
