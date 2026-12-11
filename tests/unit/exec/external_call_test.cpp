#include "exec/fixture/external_call.hpp"
#include "fixture/combinations.hpp"

#include <array>
#include <string_view>


namespace sala::sym::test
{

SYMSALA_TEST( external_call_returns_terminal_effects_without_terminal_policy )
{
    const std::array names = { "exit", "abort", "__assert_fail" };

    for_subtests( combinations( pointer_widths, names ),
        [ & ]( u32 bits, std::string_view name )
    {
        ExternalCallFixture f( bits );
        const auto arms = f.invoke( std::string( name ), {} );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        if ( name == "exit" )
            SYMSALA_CHECK( std::holds_alternative< exec::external::Complete >( arms[ 0 ].result ) );
        else
            SYMSALA_CHECK( std::holds_alternative< exec::external::Abort >( arms[ 0 ].result ) );
        f.check_unhandled( *arms[ 0 ].state );
        SYMSALA_CHECK( arms[ 0 ].state->mem.has_storage() );
    } );
}

SYMSALA_TEST( external_call_returns_owned_startup_without_starting_or_advancing )
{
    const std::array names = { "memcmp", "strlen", "strchr", "strrchr",
        "strcmp", "strncmp", "strstr", "strcpy", "strncpy", "puts", "printf" };

    for_subtests( combinations( pointer_widths, names ),
        [ & ]( u32 bits, std::string_view name )
    {
        ExternalCallFixture f( bits );
        std::vector< Expr > arguments{ f.destination, f.source };
        if ( name == "strchr" || name == "strrchr" )
            arguments.push_back( f.ctx.bv_val( 'a', 32 ) );
        else if ( name != "strlen" && name != "puts" )
            arguments.push_back( f.other );
        if ( name == "memcmp" || name == "strncmp" || name == "strncpy" )
            arguments.push_back( f.pointer( 1 ) );

        auto arms = f.invoke( std::string( name ), std::move( arguments ) );
        f.invocation = {};
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::external::StartOperation >( arms[ 0 ].result ) );

        const auto &operation = std::get< exec::external::StartOperation >( arms[ 0 ].result ).operation;
        SYMSALA_CHECK( operation.destination().identical( f.destination ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = operation.offset(),
            .expected = 0u,
        } );
        if ( name == "puts" || name == "printf" )
        {
            SYMSALA_CHECK( operation.is_print() );

            const auto &print = operation.print_scan();
            SYMSALA_CHECK( print.arguments[ 0 ].identical( f.destination ) );
            SYMSALA_CHECK( print.arguments[ 1 ].identical( f.source ) );
            if ( name == "printf" )
                SYMSALA_CHECK( print.arguments[ 2 ].identical( f.other ) );
        }
        else if ( name == "strcpy" || name == "strncpy" )
            SYMSALA_CHECK( operation.is_copy() );
        else
            SYMSALA_CHECK( operation.is_string() );

        SYMSALA_CHECK( !f.state->external );
        f.check_unhandled( *f.state );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( *f.state, f.destination, bits / 8 ).numeral_u64(),
            .expected = 17u,
        } );
    } );
}

SYMSALA_TEST( external_call_allocation_results_and_fpclass_return_advance )
{
    const std::array names = { "calloc", "realloc",
        "__llvm_intrinsic__is_fpclass_32", "__llvm_intrinsic__is_fpclass_64" };

    for_subtests( combinations( pointer_widths, names ),
        [ & ]( u32 bits, std::string_view name )
    {
        ExternalCallFixture f( bits );
        if ( name == "calloc" || name == "realloc" )
        {
            const auto arms = f.invoke( std::string( name ), { f.destination,
                name == "calloc" ? f.pointer( 1 ) : f.source, f.pointer( 2 ) } );
            f.advanced( arms );
            const auto result = f.load( *f.state, f.destination, bits / 8 );
            const auto address = result.numeral_u64();
            SYMSALA_CHECK( address );
            SYMSALA_CHECK( *address != 0 );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( *f.state, result, 1 ).numeral_u64(),
                .expected = name == "calloc" ? 0u : u64( 'a' ),
            } );
        }
        else
        {
            const auto width = name.ends_with( "32" ) ? 32u : 64u;
            const auto arms = f.invoke( std::string( name ), { f.destination,
                f.ctx.bv_zero( width ), f.ctx.bv_val( 0x40, 32 ) } );
            f.advanced( arms );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( *f.state, f.destination, 1 ).numeral_u64(),
                .expected = 1u,
            } );
        }
    } );
}

SYMSALA_TEST( external_call_scalar_inputs_record_effects_without_advancing )
{
    struct Input
    {
        const char *suffix;
        InputType type;
    };
    const std::array inputs = {
        Input{ "int", InputType::Int },
        Input{ "uint", InputType::UInt },
        Input{ "u32", InputType::UInt },
        Input{ "char", InputType::Char },
        Input{ "uchar", InputType::UChar },
        Input{ "bool", InputType::Bool },
        Input{ "short", InputType::Short },
        Input{ "ushort", InputType::UShort },
        Input{ "long", InputType::Long },
        Input{ "ulong", InputType::ULong },
        Input{ "size_t", InputType::SizeT },
        Input{ "ulonglong", InputType::ULongLong },
        Input{ "uint128", InputType::UInt128 },
        Input{ "float", InputType::Float },
        Input{ "double", InputType::Double }
    };
    for_subtests( combinations( pointer_widths, inputs ),
        [ & ]( u32 bits, Input input )
    {
        ExternalCallFixture f( bits );
        const auto destination = f.allocate( 16 );
        const auto arms = f.invoke( std::string( "__VERIFIER_nondet_" ) + input.suffix,
            { destination } );
        f.advanced( arms );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->inputs.size(),
            .expected = 1u,
        } );

        const auto &event = f.state->inputs.back();
        const auto width = input_info( input.type, bits ).width;
        SYMSALA_CHECK_EQUAL( {
            .actual = event.type,
            .expected = opt< InputType >{ input.type },
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = event.width,
            .expected = width,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = event.location.instr,
            .expected = 7u,
        } );

        const auto stored = f.load( *f.state, destination, width / 8 );
        const auto matches = f.queries.must_be_true( stored == event.value );
        SYMSALA_CHECK( matches.has_value() );
        SYMSALA_CHECK( matches.value() );
    } );
}

SYMSALA_TEST( external_call_replay_policy_validates_and_records_forced_input )
{
    enum class Replay { Valid, Exhausted, Type, Width, High, Value, Boolean };
    const std::array modes = { Replay::Valid, Replay::Exhausted, Replay::Type,
        Replay::Width, Replay::High, Replay::Value, Replay::Boolean };

    for_subtests( combinations( pointer_widths, modes ),
        [ & ]( u32 bits, Replay mode )
    {
        ExternalCallFixture f( bits );
        ConcreteTestCase test;
        test.inputs.push_back( { InputType::Int, 32, 23, 0 } );
        const char *name = "__VERIFIER_nondet_int";
        if ( mode == Replay::Exhausted )
            test.inputs.clear();
        else if ( mode == Replay::Type )
            test.inputs[ 0 ].type = InputType::UInt;
        else if ( mode == Replay::Width )
            test.inputs[ 0 ].width = 64;
        else if ( mode == Replay::High )
            test.inputs[ 0 ].high = 1;
        else if ( mode == Replay::Value )
            test.inputs[ 0 ].low = u64( 1 ) << 32;
        else if ( mode == Replay::Boolean )
        {
            name = "__VERIFIER_nondet_bool";
            test.inputs[ 0 ] = { InputType::Bool, 8, 2, 0 };
        }

        const auto arms = f.invoke( name, { f.destination }, { .forced = &test } );
        if ( mode == Replay::Valid )
        {
            f.advanced( arms );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( *f.state, f.destination, 4 ).numeral_u64(),
                .expected = 23u,
            } );
        }
        else
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = arms.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.error( arms[ 0 ] ).error.incomplete().kind,
                .expected = mem::IncompleteKind::Unsupported,
            } );
            SYMSALA_CHECK( f.state->inputs.empty() );
            f.check_unhandled( *f.state );
        }
    } );
}

SYMSALA_TEST( external_call_memory_inputs_retain_snapshots_only_by_policy )
{
    const std::array retain_modes = { false, true };
    for_subtests( combinations( pointer_widths, retain_modes ),
        [ & ]( u32 bits, bool retain )
    {
        ExternalCallFixture f( bits );
        const auto arms = f.invoke( "__VERIFIER_nondet_memory",
            { f.target, f.pointer( 2 ) }, { .retain_memory = retain } );
        f.advanced( arms );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->inputs.size(),
            .expected = 1u,
        } );

        const auto &event = f.state->inputs.back();
        SYMSALA_CHECK( event.memory );
        SYMSALA_CHECK( event.memory->address.identical( f.target ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = event.memory->snapshot.has_storage(),
            .expected = retain,
        } );

        if ( retain )
        {
            auto snapshot = *f.state;
            snapshot.mem = event.memory->snapshot;
            const auto before = f.load( snapshot, f.target, 2 );
            f.store( *f.state, f.target, 2, f.ctx.bv_val( 7, 16 ) );

            SYMSALA_CHECK( f.load( snapshot, f.target, 2 ).identical( before ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( *f.state, f.target, 2 ).numeral_u64(),
                .expected = 7u,
            } );
        }
    } );
}

SYMSALA_TEST( external_call_memory_faults_and_unsupported_signatures_are_outcomes )
{
    enum class Failure { Pointer, Symbolize, Signature, Mask, Unknown };
    const std::array failures = { Failure::Pointer, Failure::Symbolize,
        Failure::Signature, Failure::Mask, Failure::Unknown };

    for_subtests( combinations( pointer_widths, failures ),
        [ & ]( u32 bits, Failure failure )
    {
        ExternalCallFixture f( bits );
        exec::external::CallOutcomes arms;
        if ( failure == Failure::Pointer )
            arms = f.invoke( "calloc", { f.pointer( 0 ), f.pointer( 1 ), f.pointer( 2 ) } );
        else if ( failure == Failure::Symbolize )
            arms = f.invoke( "__VERIFIER_nondet_memory", { f.pointer( 0 ), f.pointer( 1 ) } );
        else if ( failure == Failure::Signature )
            arms = f.invoke( "calloc", { f.destination } );
        else if ( failure == Failure::Mask )
            arms = f.invoke( "__llvm_intrinsic__is_fpclass_32",
                { f.destination, f.ctx.bv_zero( 32 ), f.ctx.bv_val( 0x400, 32 ) } );
        else
            arms = f.invoke( "unsupported_call", {} );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );

        const auto &error = f.error( arms[ 0 ] );
        if ( failure == Failure::Pointer || failure == Failure::Symbolize )
        {
            SYMSALA_CHECK( error.error.is_fault() );
            SYMSALA_CHECK_EQUAL( {
                .actual = error.error.fault().kind,
                .expected = mem::FaultKind::InvalidAccess,
            } );
        }
        else
        {
            SYMSALA_CHECK( error.error.is_incomplete() );
            SYMSALA_CHECK_EQUAL( {
                .actual = error.error.incomplete().kind,
                .expected = mem::IncompleteKind::Unsupported,
            } );
        }

        SYMSALA_CHECK( error.guard.is_true() );
        f.check_unhandled( *arms[ 0 ].state );
    } );
}

SYMSALA_TEST( external_call_query_failures_preserve_other_allocation_arms )
{
    const std::array failed_arms = { 0u, 1u };
    const std::array stages = { QueryStage::PrepareCheck,
        QueryStage::Check, QueryStage::FinishCheck };
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( pointer_widths, failed_arms, stages, kinds ),
        [ & ]( u32 bits, u32 failed, QueryStage stage, auto kind )
    {
        ExternalCallFixture f( bits );
        f.config.alloc_failure = AllocFail::MayFail;
        f.faults.stage = stage;
        f.faults.skip = failed;
        f.faults.kind = kind;

        const auto arms = f.invoke( "calloc", { f.destination,
            f.pointer( 1 ), f.pointer( 2 ) } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.error( arms[ failed ] ).error.incomplete().kind,
            .expected = kind == exec::QueryFailureKind::Unsupported
                ? mem::IncompleteKind::Unsupported
                : mem::IncompleteKind::SolverFailure,
        } );

        SYMSALA_CHECK( std::holds_alternative< exec::eval::Advance >( arms[ 1 - failed ].result ) );
        f.check_unhandled( *arms[ 0 ].state );
        f.check_unhandled( *arms[ 1 ].state );
        f.check_recovered();
    } );
}

SYMSALA_TEST( external_call_late_pointer_store_failure_retains_earlier_advance )
{
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, auto kind )
    {
        ExternalCallFixture f( bits );
        f.config.alloc_failure = AllocFail::MayFail;
        const auto buffer = f.allocate( 2 * bits / 8 );
        const auto choose = f.ctx.fresh( "destination", f.ctx.bool_sort() );
        const auto destination = ite( choose, buffer, buffer + f.pointer( bits / 8 ) );

        u32 samples = 0;
        bool injected = false;
        f.faults.before_stage = [ & ]( QueryStage stage )
        {
            if ( stage == QueryStage::PrepareTerms )
                ++samples;
            if ( samples >= 2 && stage == QueryStage::Make )
            {
                injected = true;
                f.faults.stage = stage;
                f.faults.kind = kind;
            }
        };

        const auto arms = f.invoke( "calloc", { destination,
            f.pointer( 1 ), f.pointer( 2 ) } );
        f.faults.before_stage = {};
        f.faults.stage = QueryStage::None;
        SYMSALA_CHECK( injected );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Advance >( arms[ 0 ].result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.error( arms[ 1 ] ).error.incomplete().kind,
            .expected = kind == exec::QueryFailureKind::Unsupported
                ? mem::IncompleteKind::Unsupported
                : mem::IncompleteKind::SolverFailure,
        } );
        f.check_unhandled( *arms[ 0 ].state );
        f.check_unhandled( *arms[ 1 ].state );
    } );
}

SYMSALA_TEST( external_call_root_backend_failures_are_guarded_outcomes )
{
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, auto kind )
    {
        ExternalCallFixture f( bits );
        f.faults.stage = QueryStage::Make;
        f.faults.kind = kind;
        const auto arms = f.invoke( "calloc", { f.destination,
            f.pointer( 1 ), f.pointer( 2 ) } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );

        const auto &error = f.error( arms[ 0 ] );
        SYMSALA_CHECK( error.error.is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.error.incomplete().kind,
            .expected = kind == exec::QueryFailureKind::Unsupported
                ? mem::IncompleteKind::Unsupported
                : mem::IncompleteKind::SolverFailure,
        } );
        SYMSALA_CHECK( error.guard.is_true() );
        f.check_unhandled( *f.state );
    } );
}

SYMSALA_TEST( external_call_input_effects_follow_successful_and_faulted_memory_arms )
{
    const std::array memory_modes = { false, true };

    for_subtests( combinations( pointer_widths, memory_modes ),
        [ & ]( u32 bits, bool bulk )
    {
        ExternalCallFixture f( bits );
        const auto valid = f.ctx.fresh( "valid", f.ctx.bool_sort() );
        const auto address = ite( valid, f.target, f.pointer( 0 ) );
        const auto arms = bulk
            ? f.invoke( "__VERIFIER_nondet_memory", { address, f.pointer( 1 ) },
                { .retain_memory = true } )
            : f.invoke( "__VERIFIER_nondet_int", { address } );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );

        u32 advances = 0, faults = 0;
        for ( const auto &arm : arms )
        {
            const bool success = std::holds_alternative< exec::eval::Advance >( arm.result );
            if ( success )
                ++advances;
            else
            {
                ++faults;
                const auto &error = f.error( arm ).error;
                SYMSALA_CHECK( error.is_fault() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = error.fault().kind,
                    .expected = mem::FaultKind::InvalidAccess,
                } );
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = arm.state->inputs.size(),
                .expected = bulk && !success ? 0u : 1u,
            } );

            if ( success )
            {
                const auto &event = arm.state->inputs.back();
                SYMSALA_CHECK_EQUAL( {
                    .actual = event.location.instr,
                    .expected = 7u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = event.memory != nullptr,
                    .expected = bulk,
                } );
            }

            f.check_unhandled( *arm.state );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = advances,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = faults,
            .expected = 1u,
        } );
    } );
}

} // namespace sala::sym::test
