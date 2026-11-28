#include "framework.hpp"
#include "mem/fixture/memory.hpp"
#include "exec/state.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( ordered_histories )
{
    for_pointer_widths( []( unsigned bits )
    {
        MemoryFixture f( bits );
        exec::State parent( 1, f.memory.fork( f.state ) );
        for ( unsigned i = 0; i < 260; ++i )
        {
            parent.inputs.push_back( exec::InputEvent{ {}, bits,
                f.ctx.bv_val( i, bits ), {}, i == 129 ? "effect" : "" } );
        }

        auto child = parent;
        SYMSALA_CHECK( &parent.inputs[ 129 ] == &child.inputs[ 129 ] );

        child.inputs.push_back( exec::InputEvent{ {}, bits,
            f.ctx.bv_val( 777, bits ), {}, "child" } );
        parent.inputs.push_back( exec::InputEvent{ {}, bits,
            f.ctx.bv_val( 888, bits ), {}, "parent" } );

        unsigned i = 0;
        for ( const auto &event : child.inputs )
        {
            const auto expected = i < 260 ? i : 777;

            SYMSALA_CHECK( event.value.numeral_u64() == expected );
            if ( i == 129 )
                SYMSALA_CHECK( event.unsupported == "effect" );

            ++i;
        }

        SYMSALA_CHECK( i == 261 );
        SYMSALA_CHECK( parent.inputs.back().value.numeral_u64() == 888 );
        SYMSALA_CHECK( parent.inputs.back().unsupported == "parent" );
        SYMSALA_CHECK( child.inputs.back().unsupported == "child" );
    } );
}

} // namespace sala::sym::test
