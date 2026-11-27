#include "framework.hpp"

int main()
{
    using namespace sala::sym::test;

    for ( const auto &test : registry() )
        subtest( test.name, test.run );

    std::cout << passed << " test cases passed, " << failed << " failed\n";

    return failed || passed == 0
        ? 1
        : 0;
}
