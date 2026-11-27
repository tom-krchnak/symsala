// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

extern unsigned int __VERIFIER_nondet_uint(void);
volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

int main(void)
{
    unsigned char a = (unsigned char)__VERIFIER_nondet_uint();
    unsigned char b = (unsigned char)__VERIFIER_nondet_uint();
    unsigned char c = (unsigned char)__VERIFIER_nondet_uint();
    unsigned char d = (unsigned char)__VERIFIER_nondet_uint();
    if (a == 'b')
        if (b == 'a')
            if (c == 'd')
                if (d == '!')
                    reach_error();
    return 0;
}
