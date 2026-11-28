// RUN: %symsala_case --source "%s" --work-dir "%t" --expect incomplete \
// RUN:   --stderr-contains "unsupported: function call: other_function"

extern void other_function(void);
extern void reach_error(void);

int main(void)
{
    other_function();
    reach_error();

    return 0;
}
