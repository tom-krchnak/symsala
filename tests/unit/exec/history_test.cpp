#include "framework.hpp"
#include "mem/fixture/memory.hpp"
#include "exec/state.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( external_operation_access_and_fork_copy )
{
    MemoryFixture f( 64 );
    exec::PrintScan print
    {
        .kind = exec::PrintKind::Printf,
        .destination = f.pointer( 8 ),
        .text = f.pointer( 16 ),
        .count = f.ctx.bv_zero( 32 ),
        .arguments = { f.pointer( 8 ), f.pointer( 16 ) }
    };
    exec::ExternalOperation operation( std::move( print ) );
    auto child = operation;
    child.print_scan().phase = exec::PrintPhase::String;
    child.print_scan().arguments[ 1 ] = f.pointer( 24 );
    child.offset() = 3;

    const auto &parent = std::as_const( operation );
    SYMSALA_CHECK( parent.is_print() && !parent.is_copy() && !parent.is_string() );
    SYMSALA_CHECK( parent.print_scan().phase == exec::PrintPhase::Format );
    SYMSALA_CHECK( parent.print_scan().arguments[ 1 ].numeral_u64() == 16 );
    SYMSALA_CHECK( parent.destination().numeral_u64() == 8 );
    SYMSALA_CHECK( parent.offset() == 0 && child.offset() == 3 );
    SYMSALA_CHECK_THROWS_AS( exc::Error, operation.copy_scan() );

    operation = exec::ExternalOperation( exec::CopyScan{ .kind = exec::CopyKind::Strcpy } );
    SYMSALA_CHECK( operation.is_copy() && !operation.is_print() );
    SYMSALA_CHECK( operation.copy_scan().phase == exec::CopyPhase::Read );
    SYMSALA_CHECK( child.is_print() );
}

SYMSALA_TEST( ordered_histories )
{
    for_pointer_widths( []( unsigned bits )
    {
        MemoryFixture f( bits );
        exec::State parent( 1, f.memory.fork( f.state ) );
        for ( unsigned i = 0; i < 260; ++i )
        {
            parent.inputs.push_back( exec::InputEvent{ {}, bits,
                f.ctx.bv_val( i, bits ), {}, false, i == 129 ? "effect" : "" } );
        }

        auto child = parent;
        SYMSALA_CHECK( &parent.inputs[ 129 ] == &child.inputs[ 129 ] );

        child.inputs.push_back( exec::InputEvent{ {}, bits,
            f.ctx.bv_val( 777, bits ), {}, false, "child" } );
        parent.inputs.push_back( exec::InputEvent{ {}, bits,
            f.ctx.bv_val( 888, bits ), {}, false, "parent" } );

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
