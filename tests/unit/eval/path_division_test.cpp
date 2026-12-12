#include "eval/fixture/path_division.hpp"
#include "fixture/combinations.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( positive_symbolic_divisor_is_proven_without_constraining_it )
{
    const std::array opcodes = { Opcode::DIV, Opcode::REM };
    const std::array modifiers = { Modifier::SIGNED, Modifier::UNSIGNED };

    for_subtests( combinations( pointer_widths, opcodes, modifiers ),
        [ & ]( const u32 bits, const auto opcode, const auto modifier )
    {
        QueryFaults faults;
        PathDivisionFixture f( bits, faults );

        const auto n = f.ctx.fresh( "divisor", f.ctx.bv_sort( bits ) );
        f.set_local( 1, 13 );
        f.set_local( 2, n );
        f.certify( n == f.ctx.bv_val( 2, bits ) );
        const auto constraints = f.state->path_cond.constraints().size();
        const auto result = f.run( opcode, modifier );

        SYMSALA_CHECK_EQUAL( {
            .actual = result.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( !result[ 0 ].is_error() );

        const auto value = f.memory->load( *f.state, f.local( 0 ), bits / 8 );
        const auto expected = f.ctx.bv_val( opcode == Opcode::DIV ? 6 : 1, bits );
        const auto proof = f.queries.must_be_true( value == expected,
            f.state->path_cond.constraints() );

        SYMSALA_CHECK( proof.has_value() && proof.value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->path_cond.constraints().size(),
            .expected = constraints
        } );
    } );
}

SYMSALA_TEST( feasible_zero_or_overflow_is_not_silently_removed )
{
    const std::array overflow_cases = { false, true };
    const std::array opcodes = { Opcode::DIV, Opcode::REM };

    for_subtests( combinations( pointer_widths, overflow_cases, opcodes ),
        [ & ]( const u32 bits, const bool overflow, const auto opcode )
    {
        QueryFaults faults;
        PathDivisionFixture f( bits, faults );

        const auto symbol = f.ctx.fresh( "operand", f.ctx.bv_sort( bits ) );
        f.set_local( 1, overflow ? symbol : f.ctx.bv_val( 13, bits ) );
        f.set_local( 2, overflow ? f.ctx.bv_ones( bits ) : symbol );
        f.certify( f.ctx.TRUE );

        const auto result = f.run( opcode, Modifier::SIGNED );
        f.check_error( result, mem::IncompleteKind::Unsupported );
    } );
}

SYMSALA_TEST( signed_overflow_can_be_excluded_by_the_path )
{
    const std::array opcodes = { Opcode::DIV, Opcode::REM };
    for_subtests( combinations( pointer_widths, opcodes ),
        [ & ]( const u32 bits, const auto opcode )
    {
        QueryFaults faults;
        PathDivisionFixture f( bits, faults );

        const auto x = f.ctx.fresh( "numerator", f.ctx.bv_sort( bits ) );
        f.set_local( 1, x );
        f.set_local( 2, f.ctx.bv_ones( bits ) );
        f.certify( x == f.ctx.bv_val( 9, bits ) );
        const auto result = f.run( opcode, Modifier::SIGNED );

        SYMSALA_CHECK_EQUAL( {
            .actual = result.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( !result[ 0 ].is_error() );
    } );
}

SYMSALA_TEST( uncertified_paths_do_not_prove_safety_vacuously )
{
    QueryFaults faults;
    PathDivisionFixture f( 32, faults );

    f.state->path_cond.add( f.ctx.FALSE );
    const auto before = faults.checks;
    const auto proof = f.memory->prove_on_path( *f.state, f.ctx.TRUE );

    SYMSALA_CHECK( proof.has_value() && !proof.value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = faults.checks,
        .expected = before
    } );
}

SYMSALA_TEST( safety_query_failures_remain_typed_incomplete_outcomes )
{
    const std::array kinds =
    {
        exec::QueryFailureKind::Unknown,
        exec::QueryFailureKind::Timeout,
        exec::QueryFailureKind::Failure,
        exec::QueryFailureKind::Unsupported
    };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( const u32 bits, const auto kind )
    {
        QueryFaults faults;
        PathDivisionFixture f( bits, faults );

        const auto n = f.ctx.fresh( "n", f.ctx.bv_sort( bits ) );
        f.set_local( 1, 13 );
        f.set_local( 2, n );
        f.certify( n == f.ctx.bv_val( 2, bits ) );

        if ( kind == exec::QueryFailureKind::Unknown
                || kind == exec::QueryFailureKind::Timeout )
        {
            faults.unknown = true;
            faults.reason = kind == exec::QueryFailureKind::Timeout
                ? "timeout" : "injected unknown";
        }
        else
        {
            faults.stage = QueryStage::Check;
            faults.unsupported = kind == exec::QueryFailureKind::Unsupported;
        }

        const auto result = f.run( Opcode::DIV, Modifier::SIGNED );
        auto expected = mem::IncompleteKind::Unsupported;
        if ( kind == exec::QueryFailureKind::Unknown )
            expected = mem::IncompleteKind::SolverUnknown;
        if ( kind == exec::QueryFailureKind::Timeout )
            expected = mem::IncompleteKind::SolverTimeout;
        if ( kind == exec::QueryFailureKind::Failure )
            expected = mem::IncompleteKind::SolverFailure;

        f.check_error( result, expected );
    } );
}

} // namespace sala::sym::test
