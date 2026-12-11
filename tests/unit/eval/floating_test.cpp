#include "fixture/floating.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( arithmetic_bits )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 pointer_bits, FloatFormat format )
    {
        const auto unit = format.fraction( format.significand - 1 );
        const auto one_half = format.one + unit / 2;
        const auto two = format.one + unit;
        const auto three = one_half + unit;
        struct Case
        {
            std::string_view name;
            Opcode opcode;
            u64 left;
            u64 right;
            u64 expected;
        };
        const std::array cases =
        {
            Case{ "add", Opcode::ADD, format.one, format.one - unit, one_half },
            Case{ "sub", Opcode::SUB, format.one, two, format.one | format.sign() },
            Case{ "mul", Opcode::MUL, one_half, two, three },
            Case{ "div", Opcode::DIV, three, two, one_half },
            Case{ "divide_zero", Opcode::DIV, format.one, 0, format.infinity },
            Case{ "divide_negative_zero", Opcode::DIV, format.one, format.sign(),
                format.infinity | format.sign() },
            Case{ "zero_div_zero", Opcode::DIV, 0, 0, format.quiet_nan() },
            Case{ "inf_sub_inf", Opcode::SUB, format.infinity, format.infinity,
                format.quiet_nan() },
            Case{ "nan_payload", Opcode::ADD, format.infinity | 123, format.one,
                format.quiet_nan() },
            Case{ "negative_zero", Opcode::MUL, format.sign(), format.one, format.sign() },
            Case{ "underflow", Opcode::DIV, 1, two, 0 },
            Case{ "negative_underflow", Opcode::DIV, format.sign() | 1, two, format.sign() },
            Case{ "overflow", Opcode::MUL, format.infinity - 1, two, format.infinity },
            Case{ "ties_even", Opcode::ADD, format.one,
                format.one - u64( format.significand ) * unit, format.one },
        };

        for_subtests( combinations( cases ),
            [ & ]( const Case &entry )
        {
            FloatingEvaluatorFixture f( format, pointer_bits );

            const auto actual = f.binary( entry.opcode, Modifier::FLOATING,
                entry.left, entry.right );

            f.check( {
                .actual = actual,
                .expected = f.bits( entry.expected ),
            } );
        } );
    } );
}

SYMSALA_TEST( comparison_truth_tables )
{
    const std::array modifiers = { Modifier::FLOATING, Modifier::FLOATING_UNORDERED };
    const std::array opcodes = { Opcode::EQUAL, Opcode::UNEQUAL, Opcode::LESS,
        Opcode::LESS_EQUAL, Opcode::GREATER, Opcode::GREATER_EQUAL };

    for_subtests( combinations( pointer_widths, float_formats, modifiers, opcodes ),
        [ & ]( u32 pointer_bits, FloatFormat format, Modifier modifier, Opcode opcode )
    {
        struct Case
        {
            std::string_view name;
            u64 left;
            u64 right;
            int relation;
            bool nan;
        };
        const std::array cases =
        {
            Case{ "less", 0, format.one, -1, false },
            Case{ "greater", format.one, 0, 1, false },
            Case{ "equal", format.one, format.one, 0, false },
            Case{ "signed_zero", format.sign(), 0, 0, false },
            Case{ "infinity", format.infinity, format.one, 1, false },
            Case{ "negative_infinity", format.infinity | format.sign(), 0, -1, false },
            Case{ "left_nan", format.quiet_nan(), format.one, 0, true },
            Case{ "right_snan", format.one, format.infinity | 1, 0, true },
            Case{ "both_nan", format.quiet_nan(), format.quiet_nan() | format.sign(), 0, true },
        };

        for_subtests( combinations( cases ),
            [ & ]( const Case &entry )
        {
            FloatingEvaluatorFixture f( format, pointer_bits, true );

            bool expected = modifier == Modifier::FLOATING_UNORDERED;
            if ( !entry.nan )
            {
                switch ( opcode )
                {
                    case Opcode::EQUAL:         expected = entry.relation == 0; break;
                    case Opcode::UNEQUAL:       expected = entry.relation != 0; break;
                    case Opcode::LESS:          expected = entry.relation < 0; break;
                    case Opcode::LESS_EQUAL:    expected = entry.relation <= 0; break;
                    case Opcode::GREATER:       expected = entry.relation > 0; break;
                    case Opcode::GREATER_EQUAL: expected = entry.relation >= 0; break;
                    default: UNREACHABLE();
                }
            }
            const auto actual = f.binary( opcode, modifier, entry.left, entry.right );

            f.check( {
                .actual = actual,
                .expected = f.value( expected, 8 ),
            } );
        } );
    } );
}

SYMSALA_TEST( isnan_pair )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 pointer_bits, FloatFormat format )
    {
        struct Case
        {
            std::string_view name;
            u64 left;
            u64 right;
            bool expected;
        };
        const std::array cases =
        {
            Case{ "finite", format.one, 0, false },
            Case{ "infinite", format.infinity, format.infinity | format.sign(), false },
            Case{ "left_qnan", format.quiet_nan(), 0, true },
            Case{ "right_snan", 0, format.infinity | 1, true },
            Case{ "negative_nan", format.quiet_nan() | format.sign(), 0, true },
        };
        for_subtests( combinations( cases ),
            [ & ]( const Case &entry )
        {
            FloatingEvaluatorFixture f( format, pointer_bits, true );

            const auto actual = f.binary( Opcode::ISNAN, Modifier::FLOATING_UNORDERED,
                entry.left, entry.right );

            f.check( {
                .actual = actual,
                .expected = f.value( entry.expected, 8 ),
            } );
        } );
    } );
}

SYMSALA_TEST( neg_preserves_payloads )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 pointer_bits, FloatFormat format )
    {
        const std::array patterns = { u64( 0 ), format.sign(), format.one,
            format.one | format.sign(), u64( 1 ), format.infinity,
            format.infinity | 123, format.quiet_nan() | format.sign() | 456 };
        for_subtests( combinations( patterns ),
            [ & ]( u64 raw )
        {
            FloatingEvaluatorFixture f( format, pointer_bits );

            f.set_local( 0, raw );
            f.add_unary( Opcode::NEG, 2, 0, Modifier::FLOATING );
            const auto actual = f.evaluate( 2 );

            f.check( {
                .actual = actual,
                .expected = f.bits( raw ^ format.sign() ),
            } );
        } );
    } );
}

SYMSALA_TEST( resize_bits )
{
    struct Case
    {
        std::string_view name;
        Opcode opcode;
        u32 source_bytes;
        u32 target_bytes;
        u64 source;
        u64 expected;
    };
    const std::array cases =
    {
        Case{ "extend", Opcode::EXTEND, 4, 8, 0x3fc00000, 0x3ff8000000000000 },
        Case{ "truncate", Opcode::TRUNCATE, 8, 4, 0x3ff8000000000000, 0x3fc00000 },
        Case{ "round", Opcode::TRUNCATE, 8, 4, 0x3ff0000030000000, 0x3f800002 },
        Case{ "negative_zero", Opcode::EXTEND, 4, 8, 0x80000000, 0x8000000000000000 },
        Case{ "negative_infinity", Opcode::TRUNCATE, 8, 4, 0xfff0000000000000, 0xff800000 },
        Case{ "signaling_nan", Opcode::EXTEND, 4, 8, 0x7f800001, 0x7ff8000000000000 },
        Case{ "negative_nan", Opcode::TRUNCATE, 8, 4, 0xfff0000000000123, 0x7fc00000 },
        Case{ "overflow", Opcode::TRUNCATE, 8, 4, 0x7fefffffffffffff, 0x7f800000 },
        Case{ "underflow", Opcode::TRUNCATE, 8, 4, 1, 0 },
    };

    for_subtests( combinations( pointer_widths, cases ),
        [ & ]( u32 pointer_bits, const Case &entry )
    {
        EvaluatorFixture f( { entry.source_bytes,
            entry.target_bytes }, {}, pointer_bits );

        f.set_local( 0, entry.source );
        f.add_unary( entry.opcode, 1, 0, Modifier::FLOATING );
        const auto actual = f.evaluate( 1 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = actual,
            .expected = f.value( entry.expected, entry.target_bytes * 8 ),
        } );
    } );
}

SYMSALA_TEST( symbolic_values )
{
    const std::array opcodes = { Opcode::ADD, Opcode::EQUAL, Opcode::ISNAN };

    for_subtests( combinations( pointer_widths, float_formats, opcodes ),
        [ & ]( u32 pointer_bits, FloatFormat format, Opcode opcode )
    {
        FloatingEvaluatorFixture f( format, pointer_bits, opcode != Opcode::ADD );

        const auto raw = f.ctx.fresh( "input", f.ctx.bv_sort( format.width ) );
        f.set_local( 0, raw );
        f.set_local( 1, 0 );
        f.add_binary( opcode, 2, 0, 1, Modifier::FLOATING );
        const auto actual = f.evaluate( 2 );
        const auto input = opcode == Opcode::ADD
            ? format.one
            : opcode == Opcode::EQUAL
                ? format.sign()
                : format.infinity | 123;
        const auto expected = opcode == Opcode::ADD ? format.one : 1;

        f.solver.add( raw == f.bits( input ) );
        f.solver.add( actual != f.value( expected,
            opcode == Opcode::ADD ? format.width : 8 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.solver.check(),
            .expected = smt::SolverStatus::UNSAT,
        } );
    } );
}

SYMSALA_TEST( symbolic_divisor )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 pointer_bits, FloatFormat format )
    {
        FloatingEvaluatorFixture f( format, pointer_bits );

        const auto divisor = f.ctx.fresh( "divisor", f.ctx.bv_sort( format.width ) );
        f.set_local( 0, format.one );
        f.set_local( 1, divisor );
        f.add_binary( Opcode::DIV, 2, 0, 1, Modifier::FLOATING );
        const auto actual = f.evaluate( 2 );
        const std::array divisors = { u64( 0 ), format.sign(), format.one };

        for_subtests( combinations( divisors ),
            [ & ]( u64 raw )
        {
            const auto expected = raw == format.one
                ? format.one
                : format.infinity | raw;
            auto solver = f.solvers.create();
            solver.add( divisor == f.bits( raw ) );
            solver.add( actual != f.bits( expected ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = solver.check(),
                .expected = smt::SolverStatus::UNSAT,
            } );
        } );
    } );
}

SYMSALA_TEST( unsupported_precisions )
{
    const std::array sizes = { 2u, 10u, 16u };
    const std::array opcodes = { Opcode::ADD, Opcode::NEG, Opcode::ISNAN };

    for_subtests( combinations( pointer_widths, sizes, opcodes ),
        [ & ]( u32 pointer_bits, u32 size, Opcode opcode )
    {
        EvaluatorFixture f( { size, size,
            opcode == Opcode::ISNAN ? 1 : size }, {}, pointer_bits );

        f.set_local( 0, 0 );
        f.set_local( 1, 0 );
        f.set_local( 2, 17 );
        if ( opcode == Opcode::NEG )
            f.add_unary( opcode, 2, 0, Modifier::FLOATING );
        else
            f.add_binary( opcode, 2, 0, 1, Modifier::FLOATING );

        f.evaluator->check_unsupported( *f.state );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.memory->load( *f.state, f.local( 2 ),
                opcode == Opcode::ISNAN ? 1 : size ),
            .expected = f.value( 17, opcode == Opcode::ISNAN ? 8 : size * 8 ),
        } );
    } );
}

SYMSALA_TEST( guarded_destination )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 pointer_bits, FloatFormat format )
    {
        FloatingEvaluatorFixture f( format, pointer_bits );

        f.set_local( 0, format.one );
        f.set_local( 1, format.one );
        f.set_local( 2, 17 );
        const auto destination = f.local( 2 );
        const auto valid = f.ctx.fresh( "valid", f.ctx.bool_sort() );
        auto bindings = make_ref< exec::FrameBindings >( f.state->frame().addresses() );
        bindings->set_local( 2, ite( valid, destination,
            f.ctx.bv_zero( pointer_bits ) ) );
        f.state->frame().bindings = std::move( bindings );
        f.add_binary( Opcode::ADD, 2, 0, 1, Modifier::FLOATING );
        f.evaluator->program = Program( f.program );

        auto outcomes = f.evaluator->evaluator.step( *f.state );

        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 2u,
        } );

        unsigned completed = 0;
        unsigned faults = 0;
        for ( auto &arm : outcomes )
        {
            const bool success = result_is< exec::eval::Advance >( arm.result );
            completed += success;
            faults += arm.is_error();

            if ( arm.is_error() )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = arm.error().error.fault().kind,
                    .expected = mem::FaultKind::InvalidAccess,
                } );
            }

            const auto expected = success
                ? format.one + format.fraction( format.significand - 1 )
                : 17;
            SYMSALA_CHECK( f.feasible( *arm.state ) );
            auto solver = solver_with_path( f.solvers, arm.state->path_cond.constraints() );
            solver.add( f.memory->load( *arm.state, destination, format.width / 8 )
                != f.bits( expected ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = solver.check(),
                .expected = smt::SolverStatus::UNSAT,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = arm.state->frame().loc.instr,
                .expected = 0u,
            } );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = completed,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = faults,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( readonly_destination )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 pointer_bits, FloatFormat format )
    {
        FloatingEvaluatorFixture f( format, pointer_bits );

        const auto bytes = format.width / 8;
        const auto readonly = f.memory->allocate( *f.state, mem::AllocRequest{
            .size = f.ctx.bv_val( bytes, pointer_bits ),
            .contents = mem::InitialContents::Zero,
            .permissions = { .write = false },
        } );

        auto bindings = make_ref< exec::FrameBindings >( f.state->frame().addresses() );
        bindings->set_local( 2, readonly );
        f.state->frame().bindings = std::move( bindings );
        f.set_local( 0, format.one );
        f.set_local( 1, format.one );
        f.add_binary( Opcode::ADD, 2, 0, 1, Modifier::FLOATING );
        f.evaluator->program = Program( f.program );

        const auto outcomes = f.evaluator->evaluator.step( *f.state );

        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes[ 0 ].is_error() );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes[ 0 ].error().error.fault().kind,
            .expected = mem::FaultKind::PermissionDenied,
        } );
        f.check( {
            .actual = f.memory->load( *f.state, readonly, bytes ),
            .expected = f.bits( 0 ),
        } );
    } );
}

SYMSALA_TEST( rejected_modifiers )
{
    const std::array opcodes = { Opcode::AND, Opcode::OR, Opcode::XOR,
        Opcode::SHL, Opcode::SHR, Opcode::REM };
    const std::array modifiers = { Modifier::FLOATING, Modifier::FLOATING_UNORDERED };

    for_subtests( combinations( pointer_widths, float_formats, opcodes, modifiers ),
        [ & ]( u32 pointer_bits, FloatFormat format, Opcode opcode, Modifier modifier )
    {
        FloatingEvaluatorFixture f( format, pointer_bits );

        f.set_local( 0, format.one );
        f.set_local( 1, format.one );
        f.set_local( 2, 17 );
        f.add_binary( opcode, 2, 0, 1, modifier );

        f.evaluator->check_unsupported( *f.state );

        f.check( {
            .actual = f.memory->load( *f.state, f.local( 2 ), format.width / 8 ),
            .expected = f.bits( 17 ),
        } );
    } );
}

SYMSALA_TEST( conversion_validation )
{
    const std::array opcodes = { Opcode::F2I, Opcode::I2F };
    const std::array modifiers = { Modifier::NONE, Modifier::FLOATING,
        Modifier::FLOATING_UNORDERED };

    for_subtests( combinations( pointer_widths, opcodes, modifiers ),
        [ & ]( u32 pointer_bits, Opcode opcode, Modifier modifier )
    {
        EvaluatorFixture f( { 4, 4 }, {}, pointer_bits );

        f.set_local( 0, 0 );
        f.set_local( 1, 17 );
        f.add_unary( opcode, 1, 0, modifier );

        f.evaluator->check_unsupported( *f.state );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, f.local( 1 ), 4 ).numeral_u64(),
            .expected = 17u,
        } );
    } );
}

SYMSALA_TEST( conversion_constant_destination )
{
    const std::array opcodes = { Opcode::F2I, Opcode::I2F };

    for_subtests( combinations( pointer_widths, opcodes ),
        [ & ]( u32 pointer_bits, Opcode opcode )
    {
        EvaluatorFixture f( {}, { { 55, 0, 0, 0 } }, pointer_bits );
        const auto function = f.add_function( { 4 } );
        f.enter( function );

        f.set_local( 0, opcode == Opcode::F2I ? 0x3fc00000u : 1u );
        f.add( opcode, { { 0, Descriptor::CONSTANT }, { 0, Descriptor::LOCAL } },
            Modifier::SIGNED );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.evaluator->step( *f.state ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state,
                f.state->globals().constants[ 0 ], 4 ).numeral_u64(),
            .expected = 55u,
        } );
    } );
}

SYMSALA_TEST( checked_source_loads )
{
    const std::array missing = { 0u, 1u };

    for_subtests( combinations( pointer_widths, float_formats, missing ),
        [ & ]( u32 pointer_bits, FloatFormat format, u32 uninitialized )
    {
        FloatingEvaluatorFixture f( format, pointer_bits );

        f.set_local( 1 - uninitialized, format.one );
        f.set_local( 2, 17 );
        f.add_binary( Opcode::ADD, 2, 0, 1, Modifier::FLOATING );
        f.evaluator->program = Program( f.program );
        const auto outcomes = f.evaluator->evaluator.step( *f.state );

        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes[ 0 ].is_error() );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes[ 0 ].error().error.fault().kind,
            .expected = mem::FaultKind::Uninitialized,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.memory->load( *f.state, f.local( 2 ), format.width / 8 ),
            .expected = f.bits( 17 ),
        } );
    } );
}

} // namespace sala::sym::test
