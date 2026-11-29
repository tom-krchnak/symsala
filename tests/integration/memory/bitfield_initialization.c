// RUN: %symsala_case --source "%s" --work-dir "%t" --expect covered

volatile unsigned int error_marker;

__attribute__((noinline)) void reach_error(void)
{
    error_marker = 1;
}

struct Entry
{
    unsigned short lock;
    unsigned long long pt : 8;
    unsigned long long owner : 40;
};

int main(void)
{
    struct Entry entry;
    entry.lock = 0;
    entry.pt = 7;
    entry.owner = 42;
    if (entry.pt == 7 && entry.owner == 42)
        reach_error();
    return !error_marker;
}
