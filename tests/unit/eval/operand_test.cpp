#include "framework.hpp"
#include "fixture/evaluator.hpp"
#include "utils.hpp"

#include <array>
#include <tuple>

namespace sala::sym::test
{

SYMSALA_TEST( operand_descriptors_name )
{
    constexpr std::array cases =
    {
        std::tuple{ "local", Descriptor::LOCAL, u64( 0x1234 ) },
        std::tuple{ "parameter", Descriptor::PARAMETER, u64( 0x2345 ) },
        std::tuple{ "static", Descriptor::STATIC, u64( 0x3456 ) },
        std::tuple{ "constant", Descriptor::CONSTANT, u64( 0x4567 ) }
    };

    for ( const auto [ name, descriptor, source ] : cases )
    {
        subtest( name, [ = ]
        {
            EvaluatorFixture f( { 2, 2 }, { { 5, 0 }, { 0x67, 0x45 } } );

            f.set_local( 1, 0x1234 );

            if ( descriptor == Descriptor::PARAMETER )
            {
                f.add_parameter( 1 );
                f.add_parameter( 2 );
                f.set_parameter( 1, source );
            }
            if ( descriptor == Descriptor::STATIC )
            {
                f.add_static( 1 );
                f.add_static( 2 );
                f.set_storage( Descriptor::STATIC, 1, source );
            }

            f.add( Opcode::ADD, {
                { 0, Descriptor::LOCAL },
                { 1, descriptor },
                { 0, Descriptor::CONSTANT }
            }, u_mod );

            const auto actual = f.evaluate( 0 );
            const auto expected = f.value( source + 5, 16 );

            SYMSALA_CHECK_EQUAL( {
                .actual = actual.width(),
                .expected = 16u,
            } );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = actual,
                .expected = expected,
            } );
        } );
    }
}

} // namespace sala::sym::test
