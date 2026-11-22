#include "framework.hpp"

int main()
{
    using namespace sala::sym::test;

    for ( const auto &test : registry() )
    {
        try
        {
            test.run();
        }
        catch ( const std::exception &error )
        {
            ++failed;
            std::cerr << "FAIL " << test.name << ": " << error.what() << '\n';
        }
    }

    std::cout << passed << " subtests passed, " << failed << " failed\n";

    return failed || passed == 0 ? 1 : 0;
}
