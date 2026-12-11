#include "expr/fixture/construction.hpp"
#include "fixture/combinations.hpp"

#include <limits>


namespace sala::sym::test
{

inline constexpr std::array construction_forms = { false, true };
inline constexpr std::array variadic_operations = {
    Expr::Op::And, Expr::Op::Or, Expr::Op::Distinct };

SYMSALA_TEST( small_constructions_do_not_allocate_operand_buffers_or_copy_expressions )
{
    for_subtests( combinations( small_constructions, construction_forms ),
        [ & ]( const ConstructionCase &test, bool span )
    {
        ConstructionFixture f;
        const auto args = f.arguments( test );
        auto result = f.construct( test, args, span );
        const auto retained = f.faults.retains;

        PathAllocationProbe probe;
        for ( u32 i = 0; i < 256; ++i )
            result = f.construct( test, args, span );
        const auto counts = probe.finish();

        SYMSALA_CHECK_EQUAL( {
            .actual = counts.calls,
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = counts.bytes,
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.retains,
            .expected = retained
        } );
        f.check_shape( result, test, args );
    } );
}

SYMSALA_TEST( construction_preserves_operand_order_sorts_and_parameters )
{
    const std::array widths = { 8u, 32u, 64u, 128u };

    for_subtests( combinations( small_constructions, construction_forms, widths ),
        [ & ]( const ConstructionCase &test, bool span, u32 width )
    {
        ConstructionFixture f;
        const auto args = f.arguments( test, width );
        const auto retained = f.faults.retains;
        const auto result = f.construct( test, args, span );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.retains,
            .expected = retained
        } );
        f.check_shape( result, test, args, width );
    } );
}

SYMSALA_TEST( variadic_constructions_use_the_dynamic_fallback_only_above_three_operands )
{
    const std::array arities = { 2u, 3u, 4u, 8u };

    for_subtests( combinations( variadic_operations, arities ),
        [ & ]( Expr::Op op, u32 arity )
    {
        ConstructionFixture f;
        const ConstructionCase test{ "variadic", op, arity };
        const auto args = f.arguments( test, 64 );
        auto result = f.construct( test, args, true );
        const auto retained = f.faults.retains;

        PathAllocationProbe probe;
        for ( u32 i = 0; i < 256; ++i )
            result = f.construct( test, args, true );
        const auto counts = probe.finish();

        SYMSALA_CHECK_EQUAL( {
            .actual = counts.calls,
            .expected = arity <= 3 ? 0u : 512u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = counts.bytes,
            .expected = arity <= 3 ? 0u : 512u * arity * sizeof( smt::ExprHandle )
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.retains,
            .expected = retained
        } );
        f.check_shape( result, test, args, 64 );
    } );
}

SYMSALA_TEST( construction_results_outlive_the_input_expressions_and_operand_buffers )
{
    for_subtests( combinations( small_constructions, construction_forms ),
        [ & ]( const ConstructionCase &test, bool span )
    {
        ConstructionFixture f;
        Expr result;
        std::string expected;
        {
            const auto args = f.arguments( test );
            result = f.construct( test, args, span );
            expected = result.str();
        }

        for ( u32 i = 0; i < 32; ++i )
        {
            const auto args = f.arguments( test );
            (void) f.construct( test, args, span );
        }

        SYMSALA_CHECK( result.valid() );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.str(),
            .expected = expected
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.child_count(),
            .expected = test.arity
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &result.ctx(),
            .expected = &f.ctx
        } );
    } );
}

SYMSALA_TEST( every_construction_path_rejects_invalid_and_foreign_operands_before_the_provider )
{
    const std::array foreign_operands = { false, true };

    for_subtests( combinations( invalid_constructions, foreign_operands ),
        [ & ]( const InvalidConstruction &invalid, bool foreign )
    {
        ConstructionFixture f;
        ConstructionFixture other;
        const auto op = invalid.arity == 1 ? Expr::Op::Neg
            : invalid.arity == 2 ? Expr::Op::Add
            : invalid.arity == 3 ? Expr::Op::Ite : Expr::Op::Distinct;
        const ConstructionCase test{ invalid.name, op, invalid.arity };
        auto args = f.arguments( test );

        if ( foreign )
        {
            const auto sort = args[ invalid.position ].is_bool()
                ? other.ctx.bool_sort() : other.ctx.bv_sort( 32 );
            args[ invalid.position ] = other.ctx.fresh( "foreign", sort );
        }
        else
            args[ invalid.position ] = Expr{};

        f.faults.stage = QueryStage::Make;
        SYMSALA_CHECK_THROWS_AS( exc::Assert,
            f.construct( test, args, invalid.span ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.stage,
            .expected = QueryStage::Make
        } );
    } );
}

SYMSALA_TEST( construction_preserves_provider_arity_checks )
{
    const ConstructionCase cases[] =
    {
        { "negation empty", Expr::Op::Neg, 0 },
        { "negation binary", Expr::Op::Neg, 2 },
        { "addition unary", Expr::Op::Add, 1 },
        { "addition ternary", Expr::Op::Add, 3 },
        { "conditional binary", Expr::Op::Ite, 2 },
        { "conditional variadic", Expr::Op::Ite, 4 },
        { "and empty", Expr::Op::And, 0 },
        { "and unary", Expr::Op::And, 1 },
        { "or empty", Expr::Op::Or, 0 },
        { "or unary", Expr::Op::Or, 1 },
        { "distinct empty", Expr::Op::Distinct, 0 },
        { "distinct unary", Expr::Op::Distinct, 1 },
    };

    for_subtests( combinations( cases ), [ & ]( const ConstructionCase &test )
    {
        ConstructionFixture f;
        const auto args = f.arguments( test );
        SYMSALA_CHECK_THROWS_AS( exc::Assert,
            f.construct( test, args, true ) );
    } );
}

SYMSALA_TEST( construction_propagates_provider_failures_without_copying_operands )
{
    const std::array failures = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( small_constructions, construction_forms, failures ),
        [ & ]( const ConstructionCase &test, bool span, auto failure )
    {
        ConstructionFixture f;
        const auto args = f.arguments( test );
        const auto retained = f.faults.retains;
        f.faults.stage = QueryStage::Make;
        f.faults.kind = failure;

        if ( failure == exec::QueryFailureKind::Unsupported )
        {
            SYMSALA_CHECK_THROWS_AS( smt::Unsupported,
                f.construct( test, args, span ) );
        }
        else
        {
            SYMSALA_CHECK_THROWS_AS( smt::BackendFailure,
                f.construct( test, args, span ) );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.retains,
            .expected = retained
        } );
        f.check_shape( f.construct( test, args, span ), test, args );
    } );
}

SYMSALA_TEST( construction_preserves_parameter_width_checks )
{
    const std::array parameters = { false, true };

    for_subtests( combinations( construction_forms, parameters ),
        [ & ]( bool span, bool second )
    {
        ConstructionFixture f;
        const auto overflow = u64( std::numeric_limits< u32 >::max() ) + 1;
        const ConstructionCase test{ "overflow", Expr::Op::Add, 2,
            second ? 0 : overflow, second ? overflow : 0 };
        const auto args = f.arguments( test );

        SYMSALA_CHECK_THROWS_AS( exc::Assert,
            f.construct( test, args, span ) );
    } );
}

SYMSALA_TEST( construction_preserves_unsupported_operations_for_empty_and_nonempty_spans )
{
    const std::array arities = { 0u, 3u, 4u };

    for_subtests( combinations( arities ), [ & ]( u32 arity )
    {
        ConstructionFixture f;
        const ConstructionCase test{ "unsupported", Expr::Op::Unknown, arity };
        const auto args = f.arguments( test );

        SYMSALA_CHECK_THROWS_AS( smt::Unsupported,
            f.construct( test, args, true ) );
    } );
}

SYMSALA_TEST( construction_helpers_keep_their_sort_checks_before_the_provider )
{
    ConstructionFixture f;
    const auto byte = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );
    const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 32 ) );
    const auto boolean = f.ctx.fresh( "boolean", f.ctx.bool_sort() );
    const auto array = f.ctx.const_array( f.ctx.bv_sort( 8 ), byte );
    f.faults.stage = QueryStage::Make;

    SYMSALA_CHECK_THROWS_AS( exc::Assert, byte + word );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, boolean + boolean );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, byte && byte );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, ite( byte, byte, byte ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, ite( boolean, byte, word ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, select( array, word ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, store( array, byte, word ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.stage,
        .expected = QueryStage::Make
    } );
}

SYMSALA_TEST( dynamic_operand_buffer_allocation_failures_leave_inputs_usable )
{
    const std::array allowances = { 0u, 1u };

    for_subtests( combinations( variadic_operations, allowances ),
        [ & ]( Expr::Op op, u32 allowance )
    {
        ConstructionFixture f;
        const ConstructionCase test{ "variadic", op, 8 };
        const auto args = f.arguments( test );
        {
            PathAllocationProbe probe( allowance );
            SYMSALA_CHECK_THROWS_AS( std::bad_alloc,
                f.construct( test, args, true ) );
        }
        f.check_shape( f.construct( test, args, true ), test, args );
    } );
}

} // namespace sala::sym::test
