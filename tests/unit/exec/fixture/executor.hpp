#pragma once

#include "framework.hpp"
#include "exec/exec.hpp"
#include "sala/streaming_utils.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory_inspection.hpp"
#include "fixture/program_builder.hpp"

#include <initializer_list>
#include <string_view>
#include <type_traits>


namespace sala::sym::test
{

struct ExecutorFixture : ProgramBuilder, MemoryInspection
{
    struct InspectingExecutor : exec::Executor
    {
        InspectingExecutor( Program program, const ExecConfig &config )
            : exec::Executor( std::move( program ), config,
                [ this ]( const exec::State &state )
                {
                    if ( snapshots.size() <= state.id )
                        snapshots.resize( state.id + 1 );
                    snapshots[ state.id ] = state;
                } )
        {}

        exec::RunResult run()
        {
            snapshots.clear();
            return exec::Executor::run();
        }

        const exec::State &inspected_state( u64 index ) const
        {
            if ( index < snapshots.size() && snapshots[ index ] )
                return *snapshots[ index ];
            const auto *live = find_live_state( static_cast< u32 >( index ) );
            SYMSALA_CHECK( live != nullptr );
            return *live;
        }

        std::vector< opt< exec::State > > snapshots;
    };

    u64 pointer_bytes() const { return test::pointer_bytes( config.layout.ptr_bits ); }

    void cover_error_call( std::string target = "reach_error" )
    {
        config.analysis = Coverage{ Coverage::Kind::ErrorCall, std::move( target ) };
    }

    explicit ExecutorFixture( unsigned bits = 64 )
        : ProgramBuilder( bits )
    {
        config.layout.ptr_bits = bits;
        config.output.enabled = false;
    }

    u32 expect_equal( u32 function, u32 source, Operand value, u64 expected, u32 bytes )
    {
        auto &f = program.function_ref( function );
        const auto condition = static_cast< u32 >( f.local_variables().size() );

        f.push_back_local_variable().set_num_bytes( 1 );
        const auto literal = constant( expected, bytes );
        const auto good = block( function );
        const auto bad = block( function );

        emit( function, source, Opcode::EQUAL,
            "l" + sala::instruction_descriptor_to_string( value.descriptor ) + "c",
            { condition, value.index, literal }, "u" );

        emit( function, source, Opcode::BRANCH, "l", { condition } );

        auto &branch = program.function_ref( function ).basic_block_ref( source );
        branch.push_back_successor( bad );
        branch.push_back_successor( good );

        emit( function, bad, Opcode::__INVALID__ );
        return good;
    }

    // The first run snapshots program and config; later runs restart that executor.
    // Reset executor explicitly to use a modified program or configuration.
    exec::RunResult run()
    {
        if ( !executor )
            executor = make_ptr< InspectingExecutor >( Program( program ), config );

        const auto result = executor->run();
        check_statistics();
        return result;
    }

    void check_statistics() const
    {
        if constexpr ( !Statistics::enabled )
            return;

        ExecStatistics expected;
        for ( u64 i = 0; i < executor->num_states(); ++i )
        {
            ++expected.states;
            switch ( executor->inspected_state( i ).status() )
            {
                case exec::State::Status::Running:    ++expected.running;    break;
                case exec::State::Status::Completed:  ++expected.completed;  break;
                case exec::State::Status::Aborted:    ++expected.aborted;    break;
                case exec::State::Status::Covered:    ++expected.covered;    break;
                case exec::State::Status::Infeasible: ++expected.infeasible; break;
                case exec::State::Status::Error:      ++expected.errors;     break;
                case exec::State::Status::Incomplete: ++expected.incomplete; break;
            }
        }

        const auto &actual = executor->statistics().exec;
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.states,
            .expected = expected.states,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.running,
            .expected = expected.running,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.completed,
            .expected = expected.completed,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.aborted,
            .expected = expected.aborted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.covered,
            .expected = expected.covered,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.infeasible,
            .expected = expected.infeasible,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.errors,
            .expected = expected.errors,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.incomplete,
            .expected = expected.incomplete,
        } );
    }

    const exec::State &state( u64 index = 0 ) const
    {
        SYMSALA_CHECK( executor != nullptr );
        return executor->inspected_state( index );
    }

    template< typename Error >
    const Error &failure() const
    {
        const auto &terminal = state().terminal;
        SYMSALA_CHECK( terminal.has_value() );
        SYMSALA_CHECK( terminal->guard.valid() && terminal->guard.is_bool() );
        if constexpr ( std::is_same_v< Error, exec::ProgramError > )
            return terminal->error.program_error();
        else if constexpr ( std::is_same_v< Error, mem::Fault > )
            return terminal->error.fault();
        else
        {
            static_assert( std::is_same_v< Error, mem::Incomplete > );
            return terminal->error.incomplete();
        }
    }

    void check_completed() const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = state().status(),
            .expected = exec::State::Status::Completed,
        } );
        SYMSALA_CHECK( !state().terminal );
        SYMSALA_CHECK( state().frames.empty() );
    }

    struct FaultCheck
    {
        mem::FaultKind expected;
    };

    void check_fault( FaultCheck request ) const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = state().status(),
            .expected = exec::State::Status::Error,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = failure< mem::Fault >().kind,
            .expected = request.expected,
        } );
    }

    struct IncompleteCheck
    {
        mem::IncompleteKind expected;
    };

    void check_incomplete( IncompleteCheck request = {
        .expected = mem::IncompleteKind::Unsupported,
    } ) const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = state().status(),
            .expected = exec::State::Status::Incomplete,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = failure< mem::Incomplete >().kind,
            .expected = request.expected,
        } );
    }

    ExecConfig config;
    ptr< InspectingExecutor > executor;
};

} // namespace sala::sym::test
