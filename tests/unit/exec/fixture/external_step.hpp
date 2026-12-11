#pragma once

#include "exec/fixture/query_failure.hpp"
#include "core/config.hpp"
#include "exec/external/step.hpp"
#include "exec/mem/memory.hpp"


namespace sala::sym::test
{

enum class ExternalStepCase
{
    Length,
    Comparison,
    CopyRead,
    CopyCheck,
    CopyWrite,
    Format,
    OutputString,
    Puts,
};

struct ExternalStepFixture : QueryFailureFixture
{
    explicit ExternalStepFixture( u32 bits )
        : config{ .layout = { .ptr_bits = bits } }
        , memory( config, ctx, states, queries )
    {
        state = &states.create( memory.initial() );
        state->frames.push_back( exec::Frame{ .loc = { .instr = 7 } } );
        state->depth = 13;

        source = allocate( 2 );
        other = allocate( 2 );
        target = allocate( 4 );
        destination = allocate( bits / 8 );
        store( *state, source, 1, ctx.bv_val( 'a', 8 ) );
        store( *state, other, 1, ctx.bv_val( 'a', 8 ) );
        store( *state, destination, bits / 8, ctx.bv_val( 17, bits ) );
    }

    Expr pointer( u64 value )
    {
        return ctx.bv_val( value, config.layout.ptr_bits );
    }

    Expr allocate( u64 bytes,
        mem::InitialContents contents = mem::InitialContents::Zero )
    {
        auto arms = memory.allocate( *state, mem::AllocRequest{
            .size = pointer( bytes ), .contents = contents } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( arms[ 0 ].result.has_value() );

        return arms[ 0 ].result.value().base;
    }

    void store( exec::State &state, const Expr &address,
        u64 bytes, const Expr &value )
    {
        const auto arms = memory.store( state, address, bytes, value );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( arms[ 0 ].result.has_value() );
    }

    Expr load( exec::State &state, const Expr &address, u64 bytes )
    {
        auto arms = memory.load( state, address, bytes );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( arms[ 0 ].result.has_value() );

        return std::move( arms[ 0 ].result.value() );
    }

    void start( ExternalStepCase which )
    {
        using Case = ExternalStepCase;
        if ( which == Case::Length || which == Case::Comparison )
        {
            state->external.emplace( exec::StringScan{
                .kind = which == Case::Length
                    ? exec::StringKind::Strlen : exec::StringKind::Memcmp,
                .destination = destination, .left = source, .right = other,
                .length = pointer( 2 ), .result = ctx.bv_zero( 32 ) } );
        }
        else if ( which == Case::CopyRead || which == Case::CopyCheck
            || which == Case::CopyWrite )
        {
            state->external.emplace( exec::CopyScan{
                .kind = exec::CopyKind::Strcpy, .destination = destination,
                .target = target, .source = source, .source_bytes = 2,
                .phase = which == Case::CopyRead ? exec::CopyPhase::Read
                    : which == Case::CopyCheck ? exec::CopyPhase::Check
                    : exec::CopyPhase::Write } );
        }
        else
        {
            state->external.emplace( exec::PrintScan{
                .kind = which == Case::Puts
                    ? exec::PrintKind::Puts : exec::PrintKind::Printf,
                .destination = destination, .text = source,
                .count = ctx.bv_zero( 32 ),
                .arguments = { destination, source, source },
                .next_argument = 3,
                .phase = which == Case::OutputString
                    ? exec::PrintPhase::String : exec::PrintPhase::Format } );
        }
    }

    exec::eval::Outcomes step()
    {
        return exec::external::step( *state, memory, states, queries );
    }

    void check_unhandled( const exec::State &child )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = child.status(),
            .expected = exec::State::Status::Running,
        } );
        SYMSALA_CHECK( !child.terminal.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.frame().loc.instr,
            .expected = 7u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.depth,
            .expected = 13u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = _stats.eval.instructions,
            .expected = 0u,
        } );
    }

    ExecConfig config;
    exec::StateManager states{ _stats.exec };
    exec::MemoryAccess memory;
    exec::State *state;
    Expr source, other, target, destination;
};

} // namespace sala::sym::test
