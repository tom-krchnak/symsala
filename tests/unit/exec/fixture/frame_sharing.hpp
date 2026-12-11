#pragma once

#include "framework.hpp"
#include "exec/state.hpp"
#include "exec/fixture/path_allocations.hpp"

#include <limits>


namespace sala::sym::test
{

struct FrameRestoreCase
{
    const char *name;
    u32 history;
    u32 checkpoint;
};

inline constexpr FrameRestoreCase frame_restores[] =
{
    { "single", 1, 0 },
    { "partial first chunk", 31, 0 },
    { "partial prefix", 31, 15 },
    { "full first chunk", 32, 31 },
    { "drop second chunk", 33, 0 },
    { "first boundary", 33, 31 },
    { "keep second chunk", 33, 32 },
    { "drop two chunks", 65, 0 },
    { "keep one chunk", 65, 31 },
    { "partial second chunk", 65, 32 },
    { "keep two chunks", 65, 63 },
    { "keep third chunk", 65, 64 },
    { "long partial prefix", 257, 128 },
};

enum class FrameMutation { Assign, Call, Return, Restore };

struct FrameSharingFixture
{
    FrameSharingFixture( u32 depth, u32 history )
        : parent( states.create( mem::State{} ) )
    {
        for ( u32 i = 0; i < depth; ++i )
        {
            exec::Frame frame
            {
                .loc = { .func = i, .block = i + 1, .instr = i + 2 },
                .scope = parent.new_scope(),
                .bindings = make_ref< exec::FrameBindings >()
            };

            for ( u32 j = 0; j < history; ++j )
            {
                frame.dynamic_scopes.push_back( parent.new_scope() );
                const auto token = parent.new_stack_token(
                    std::numeric_limits< u64 >::max() );
                SYMSALA_CHECK( token.has_value() );

                frame.checkpoints.push_back(
                    { *token, frame.dynamic_scopes.size() } );
            }

            parent.frames.push_back( std::move( frame ) );
        }
    }

    void check_frame( const exec::Frame &actual, const exec::Frame &expected )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.loc.func,
            .expected = expected.loc.func
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.loc.block,
            .expected = expected.loc.block
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.loc.instr,
            .expected = expected.loc.instr
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.scope,
            .expected = expected.scope
        } );
        SYMSALA_CHECK( actual.bindings == expected.bindings );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.dynamic_scopes.size(),
            .expected = expected.dynamic_scopes.size()
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.checkpoints.size(),
            .expected = expected.checkpoints.size()
        } );

        for ( u64 i = 0; i < expected.dynamic_scopes.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.dynamic_scopes[ i ],
                .expected = expected.dynamic_scopes[ i ]
            } );
        }

        for ( u64 i = 0; i < expected.checkpoints.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.checkpoints[ i ].token,
                .expected = expected.checkpoints[ i ].token
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.checkpoints[ i ].dynamic_count,
                .expected = expected.checkpoints[ i ].dynamic_count
            } );
        }
    }

    void check_stack( const exec::State &actual, const exec::State &expected )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.frames.size(),
            .expected = expected.frames.size()
        } );

        for ( u64 i = 0; i < expected.frames.size(); ++i )
            check_frame( actual.frames[ i ], expected.frames[ i ] );
    }

    ExecStatistics stats;
    exec::StateManager states{ stats };
    exec::State &parent;
};

} // namespace sala::sym::test
