#include "exec/fixture/frame_sharing.hpp"
#include "fixture/combinations.hpp"
#include "utils/iter.hpp"

#include <array>
#include <vector>


namespace sala::sym::test
{

SYMSALA_TEST( state_copies_allocate_only_the_active_frame_independent_of_depth_and_history )
{
    const std::array depths = { 0u, 1u, 8u, 64u, 256u };
    const std::array histories = { 0u, 1u, 64u };

    for_subtests( combinations( depths, histories ),
        [ & ]( u32 depth, u32 history )
    {
        FrameSharingFixture f( depth, history );
        std::vector< exec::State > copies;
        copies.reserve( 64 );

        PathAllocationProbe probe;
        for ( u32 i = 0; i < 64; ++i )
            copies.push_back( f.parent );

        const auto allocations = probe.finish();

        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.calls,
            .expected = depth ? 64u : 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.bytes,
            .expected = depth ? 64u * sizeof( exec::Frame ) : 0u
        } );
        f.check_stack( copies.front(), f.parent );
        f.check_stack( copies.back(), f.parent );
    } );
}

SYMSALA_TEST( manager_fork_allocations_are_independent_of_frame_depth_and_history )
{
    const std::array depths = { 0u, 1u, 64u, 256u };
    const std::array histories = { 0u, 64u };

    for_subtests( combinations( depths, histories ),
        [ & ]( u32 depth, u32 history )
    {
        FrameSharingFixture f( depth, history );
        PathAllocationProbe probe;
        const auto &child = f.states.fork( f.parent );
        const auto allocations = probe.finish();

        SYMSALA_CHECK( allocations.calls <= 3 );
        SYMSALA_CHECK( allocations.bytes <= sizeof( exec::State )
            + sizeof( exec::Frame ) + 16 * sizeof( void * ) );
        f.check_stack( child, f.parent );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.id,
            .expected = 1u
        } );
    } );
}

SYMSALA_TEST( current_frame_updates_after_a_fork_do_not_detach_suspended_callers )
{
    const std::array depths = { 1u, 32u, 33u, 256u };
    const std::array histories = { 0u, 64u };

    for_subtests( combinations( depths, histories ),
        [ & ]( u32 depth, u32 history )
    {
        FrameSharingFixture f( depth, history );
        auto &child = f.states.fork( f.parent );
        const auto before = child.frame().loc.instr;

        PathAllocationProbe probe( 0 );
        for ( u32 i = 0; i < 10000; ++i )
            ++child.frame().loc.instr;

        const auto allocations = probe.finish();

        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.calls,
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.frame().loc.instr,
            .expected = before + 10000
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.parent.frame().loc.instr,
            .expected = before
        } );
    } );
}

SYMSALA_TEST( forked_calls_and_returns_preserve_every_caller_and_sibling )
{
    const std::array depths = { 1u, 31u, 32u, 33u, 64u, 65u, 257u };
    const std::array histories = { 0u, 33u };

    for_subtests( combinations( depths, histories ),
        [ & ]( u32 depth, u32 history )
    {
        FrameSharingFixture f( depth, history );
        auto left = f.parent;
        auto right = left;
        left.frames.push_back( exec::Frame{ .loc = { .func = 999 } } );
        left.frame().loc.instr = 41;
        left.frames.pop_back();
        f.check_stack( left, f.parent );

        for ( u32 remaining = depth; remaining > 0; --remaining )
        {
            f.check_frame( left.frame(), f.parent.frames[ remaining - 1 ] );
            left.frame().loc.instr += 100;
            left.frames.pop_back();
        }

        SYMSALA_CHECK( left.frames.empty() );
        f.check_stack( right, f.parent );

        right.frame().dynamic_scopes.push_back( right.new_scope() );
        right.frame().checkpoints.push_back(
            { 9000, right.frame().dynamic_scopes.size() } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.parent.frame().dynamic_scopes.size(),
            .expected = history
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.parent.frame().checkpoints.size(),
            .expected = history
        } );
    } );
}

SYMSALA_TEST( reverse_frame_iteration_uses_the_same_current_frame_identity )
{
    const std::array depths = { 0u, 1u, 32u, 33u, 65u };

    for_subtests( combinations( depths ),
        [ & ]( u32 depth )
    {
        FrameSharingFixture f( depth, 1 );
        auto copy = f.parent;
        const auto &frames = copy.frames;
        u32 index = depth;

        for ( const auto &frame : util::reversed( frames ) )
        {
            --index;
            SYMSALA_CHECK_EQUAL( {
                .actual = &frame,
                .expected = &frames[ index ]
            } );

            if ( index == depth - 1 )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = &frame,
                    .expected = &frames.back()
                } );
            }
            f.check_frame( frame, f.parent.frames[ index ] );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = index,
            .expected = 0u
        } );

        if ( depth )
            f.check_frame( frames.front(), f.parent.frames.front() );
    } );
}

SYMSALA_TEST( popping_and_clearing_release_unshared_frame_bindings_promptly )
{
    const std::array depths = { 1u, 32u, 33u, 65u, 257u };

    for_subtests( combinations( depths ),
        [ & ]( u32 depth )
    {
        FrameSharingFixture f( depth, 0 );
        std::vector< std::weak_ptr< const exec::FrameBindings > > bindings;
        for ( u32 i = 0; i < depth; ++i )
            bindings.push_back( f.parent.frames[ i ].bindings );

        auto child = f.parent;
        f.parent.frames.clear();

        for ( u32 remaining = depth; remaining > 0; --remaining )
        {
            SYMSALA_CHECK( !bindings[ remaining - 1 ].expired() );
            child.frames.pop_back();
            SYMSALA_CHECK( bindings[ remaining - 1 ].expired() );
        }

        SYMSALA_CHECK( child.frames.empty() );
    } );
}

SYMSALA_TEST( frame_stack_copies_assignments_and_moves_keep_valid_independent_values )
{
    const std::array depths = { 0u, 1u, 33u, 65u };

    for_subtests( combinations( depths ),
        [ & ]( u32 depth )
    {
        FrameSharingFixture f( depth, 33 );
        auto copy = f.parent;
        copy = copy;
        f.check_stack( copy, f.parent );

        auto moved = std::move( copy );
        SYMSALA_CHECK( copy.frames.empty() );
        f.check_stack( moved, f.parent );

        copy.frames.push_back( exec::Frame{ .loc = { .func = 777 } } );
        moved = copy;
        SYMSALA_CHECK_EQUAL( {
            .actual = moved.frames.size(),
            .expected = 1u
        } );

        moved.frame().loc.func = 888;
        SYMSALA_CHECK_EQUAL( {
            .actual = copy.frame().loc.func,
            .expected = 777u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.parent.frames.size(),
            .expected = depth
        } );

        if ( depth )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.parent.frame().loc.func,
                .expected = depth - 1
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.parent.frame().checkpoints.size(),
                .expected = 33u
            } );
        }
    } );
}

} // namespace sala::sym::test
