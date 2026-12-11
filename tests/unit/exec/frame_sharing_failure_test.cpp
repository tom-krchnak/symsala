#include "exec/fixture/frame_sharing.hpp"
#include "fixture/combinations.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( frame_history_restore_and_append_preserve_shared_prefixes_and_siblings )
{
    for_subtests( combinations( frame_restores ),
        [ & ]( const FrameRestoreCase &test )
    {
        FrameSharingFixture f( 3, test.history );
        auto child = f.parent;
        auto sibling = child;
        const auto keep = test.checkpoint + 1;
        child.frame().restore_checkpoint( test.checkpoint );

        SYMSALA_CHECK_EQUAL( {
            .actual = child.frame().dynamic_scopes.size(),
            .expected = keep
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.frame().checkpoints.size(),
            .expected = keep
        } );

        for ( u32 i = 0; i < keep; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = child.frame().dynamic_scopes[ i ],
                .expected = f.parent.frame().dynamic_scopes[ i ]
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = child.frame().checkpoints[ i ].token,
                .expected = f.parent.frame().checkpoints[ i ].token
            } );
        }

        child.frame().dynamic_scopes.push_back( 99999 );
        child.frame().checkpoints.push_back( { 88888, keep + 1 } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.frame().dynamic_scopes.back(),
            .expected = 99999u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.frame().checkpoints.back().token,
            .expected = 88888u
        } );
        f.check_stack( sibling, f.parent );
        f.check_frame( child.frames.front(), f.parent.frames.front() );
    } );
}

SYMSALA_TEST( failed_frame_mutations_do_not_publish_partial_stacks_or_history_pairs )
{
    const std::array depths = { 1u, 32u, 33u, 65u };
    const std::array operations = { FrameMutation::Assign, FrameMutation::Call,
        FrameMutation::Return, FrameMutation::Restore };

    for_subtests( combinations( depths, operations ),
        [ & ]( u32 depth, FrameMutation operation )
    {
        bool succeeded = false;
        for ( u32 allowance = 0; allowance < 16; ++allowance )
        {
            FrameSharingFixture f( depth, 65 );
            auto child = f.parent;
            child.frame().loc.instr = 12345;
            const auto before = child;
            bool failed = false;

            try
            {
                PathAllocationProbe probe( allowance );
                switch ( operation )
                {
                    case FrameMutation::Assign:
                        child.frames = f.parent.frames;
                        break;
                    case FrameMutation::Call:
                        child.frames.push_back( exec::Frame{ .loc = { .func = 999 } } );
                        break;
                    case FrameMutation::Return:
                        child.frames.pop_back();
                        break;
                    case FrameMutation::Restore:
                        child.frame().restore_checkpoint( 32 );
                        break;
                }
            }
            catch ( const std::bad_alloc & )
            {
                failed = true;
            }

            if ( failed )
            {
                f.check_stack( child, before );
                continue;
            }

            succeeded = true;
            switch ( operation )
            {
                case FrameMutation::Assign:
                    f.check_stack( child, f.parent );
                    break;
                case FrameMutation::Call:
                    SYMSALA_CHECK_EQUAL( {
                        .actual = child.frames.size(),
                        .expected = depth + 1
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = child.frame().loc.func,
                        .expected = 999u
                    } );
                    child.frames.pop_back();
                    f.check_stack( child, before );
                    break;
                case FrameMutation::Return:
                    SYMSALA_CHECK_EQUAL( {
                        .actual = child.frames.size(),
                        .expected = depth - 1
                    } );

                    if ( depth > 1 )
                        f.check_frame( child.frame(), f.parent.frames[ depth - 2 ] );
                    break;
                case FrameMutation::Restore:
                    SYMSALA_CHECK_EQUAL( {
                        .actual = child.frame().dynamic_scopes.size(),
                        .expected = 33u
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = child.frame().checkpoints.size(),
                        .expected = 33u
                    } );
                    break;
            }
            break;
        }

        SYMSALA_CHECK( succeeded );
    } );
}

SYMSALA_TEST( frame_stack_self_assignment_and_self_move_do_not_allocate_or_change_values )
{
    FrameSharingFixture f( 65, 65 );
    auto child = f.parent;
    auto &same = child.frames;
    PathAllocationProbe probe( 0 );
    child.frames = same;
    child.frames = std::move( same );
    const auto allocations = probe.finish();

    SYMSALA_CHECK_EQUAL( {
        .actual = allocations.calls,
        .expected = 0u
    } );
    f.check_stack( child, f.parent );
}

SYMSALA_TEST( rejected_frame_history_restores_leave_both_histories_unchanged )
{
    FrameSharingFixture f( 1, 33 );
    auto child = f.parent;
    SYMSALA_CHECK_THROWS_AS( exc::Assert, child.frame().restore_checkpoint( 33 ) );
    f.check_stack( child, f.parent );

    child.frame().checkpoints.push_back( { 77777, 34 } );
    const auto before = child;
    SYMSALA_CHECK_THROWS_AS( exc::Assert, child.frame().restore_checkpoint( 33 ) );
    f.check_stack( child, before );
}

SYMSALA_TEST( very_deep_frame_stacks_release_without_recursive_parent_destruction )
{
    FrameSharingFixture f( 20000, 0 );
    auto child = f.parent;
    f.parent.frames.clear();
    child.frames.clear();
    SYMSALA_CHECK( child.frames.empty() );

    child.frames.push_back( exec::Frame{ .loc = { .func = 7 } } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.frame().loc.func,
        .expected = 7u
    } );
}

SYMSALA_TEST( repeated_private_calls_and_stack_restores_reuse_their_warmed_storage )
{
    const std::array calls = { false, true };
    for_subtests( combinations( calls ), [ & ]( bool call )
    {
        FrameSharingFixture f( 1, 0 );
        auto child = f.parent;
        child.frame().checkpoints.push_back( { 1, 0 } );

        if ( call )
        {
            child.frames.push_back( exec::Frame{} );
            child.frames.pop_back();
        }
        else
        {
            child.frame().dynamic_scopes.push_back( child.new_scope() );
            child.frame().restore_checkpoint( 0 );
        }

        PathAllocationProbe probe( 0 );
        for ( u32 i = 0; i < 10000; ++i )
        {
            if ( call )
            {
                child.frames.push_back( exec::Frame{} );
                child.frames.pop_back();
            }
            else
            {
                child.frame().dynamic_scopes.push_back( child.new_scope() );
                child.frame().restore_checkpoint( 0 );
            }
        }

        const auto allocations = probe.finish();
        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.calls,
            .expected = 0u
        } );
        SYMSALA_CHECK( child.frame().dynamic_scopes.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.frame().checkpoints.size(),
            .expected = 1u
        } );
    } );
}

} // namespace sala::sym::test
