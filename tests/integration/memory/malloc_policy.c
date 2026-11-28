// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered
// RUN: echo 'COVER( init(main()), FQL(COVER EDGES(@CALL(allocation_failed))) )' > "%t/failure.prp"
// RUN: %symsala --allocation-failure never --property "%t/failure.prp" \
// RUN:   --output-dir "%t/never" "%t/input.json" | grep '^NOT_COVERED(error-call)$'
// RUN: %symsala --allocation-failure may-fail --property "%t/failure.prp" \
// RUN:   --output-dir "%t/may-fail" "%t/input.json" | grep '^COVERED(error-call)$'

#include <stdlib.h>

volatile unsigned int error_marker;

void reach_error(void)
{
    error_marker = 1;
}

void allocation_failed(void)
{
    error_marker = 2;
}

int main(void)
{
    void *value = malloc(4);

    if (value)
        reach_error();
    else
        allocation_failed();

    free(value);
    return 0;
}
