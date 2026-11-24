#pragma once

#include "eval/fixture/evaluator.hpp"
#include "exec/mem/transition.hpp"


namespace sala::sym::test
{

struct MemoryStepFixture : EvaluatorFixture
{
    explicit MemoryStepFixture( unsigned bits = 64, il< il< u8 > > constants = {} )
        : EvaluatorFixture( { bits / 8, 4 }, constants, bits )
    {}

    mem::LoadSpec load_spec()
    {
        return { .access = { .value_bits = 32, .byte_extent = 4 },
            .enable = ctx.bool_val( true ) };
    }

    mem::StoreSpec store_spec()
    {
        return { .access = { .value_bits = 32, .byte_extent = 4,
            .kind = mem::AccessKind::Write }, .enable = ctx.bool_val( true ) };
    }

    Expr allocate( mem::InitialContents contents = mem::InitialContents::Zero )
    {
        return memory->allocate( *state, mem::AllocRequest{
            .size = value( 4, program.num_cpu_bits() ), .contents = contents } );
    }

    void loaded( exec::State &success, Expr value )
    {
        memory->store( success, success.frame().locals[ 1 ], 4, value );
        values.push_back( std::move( value ) );
        stored( success, Unit{} );
    }

    void stored( exec::State &success, Unit )
    {
        ++success.frame().loc.instr;
        successes.push_back( &success );
    }

    void failed( exec::State &failure, exec::Terminal::Error error, Expr guard )
    {
        failure.path_cond.add( guard );
        failure.status = std::holds_alternative< mem::Incomplete >( error )
            ? exec::State::Status::Incomplete : exec::State::Status::Error;
        failure.terminal = exec::Terminal{ std::move( guard ), failure.frame().loc,
            std::move( error ) };
        failures.push_back( &failure );
    }

    void load( const Expr &address, const mem::LoadSpec &spec )
    {
        record( memory->load( *state, address, spec ),
            [ this ]( exec::State &s, Expr v ) { loaded( s, std::move( v ) ); } );
    }

    void store( const Expr &address, const Expr &value, const mem::StoreSpec &spec )
    {
        record( memory->store( *state, address, value, spec ),
            [ this ]( exec::State &s, Unit v ) { stored( s, v ); } );
    }

    template< typename T, typename Success >
    void consume( mem::Memory::Step< T > step, Success &&success )
    {
        exec::MemoryTransitions transitions( states, queries );
        record( transitions.apply( *state, std::move( step ) ), success );
    }

    template< typename T, typename Success >
    void record( exec::MemoryOutcomes< T > arms, Success &&success )
    {
        for ( auto &arm : arms )
            if ( arm.result.has_value() )
                success( *arm.state, std::move( arm.result.value() ) );
            else
                failed( *arm.state, std::move( arm.result.error() ), arm.guard );
    }

    bool feasible( const exec::State &state )
    {
        const auto result = queries.may_be_true( ctx.bool_val( true ),
            state.path_cond.constraints() );
        const auto *answer = std::get_if< bool >( &result );
        SYMSALA_CHECK( answer );
        return *answer;
    }

    Expr peek( const exec::State &state, const Expr &address, u64 bytes )
    {
        auto inspection = state;
        inspection.status = exec::State::Status::Running;
        inspection.terminal.reset();
        return memory->load( inspection, address, bytes );
    }

    std::vector< exec::State * > successes;
    std::vector< exec::State * > failures;
    std::vector< Expr > values;
};

} // namespace sala::sym::test
