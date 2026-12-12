#include "fixture/branch_fold.hpp"
#include "fixture/combinations.hpp"
#include "eval/fixture/evaluator.hpp"
#include "exec/fixture/fold_direct_read.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( bounded_direct_object_loads_are_not_opaque_observers )
{
    using Read = FoldDirectReadFixture::Read;
    const std::array kinds = { Read::Direct, Read::Offset, Read::EscapingOffset,
        Read::NegativeOffset, Read::Overflow, Read::DynamicOffset, Read::Forged,
        Read::InterveningCall, Read::AddressTakenTemporary, Read::WrongPointerWidth };

    for_subtests( combinations( pointer_widths, kinds ), [ & ]( u32 bits, Read kind )
    {
        FoldDirectReadFixture f( bits );
        const auto shape = f.reader( kind );
        const bool bounded = kind == Read::Direct || kind == Read::Offset;
        SYMSALA_CHECK_EQUAL( {
            .actual = f.recognized( shape ),
            .expected = bounded
        } );
    } );
}

SYMSALA_TEST( bounded_direct_object_loads_preserve_execution_and_astar_depth )
{
    using Read = FoldDirectReadFixture::Read;
    const std::array kinds = { Read::Direct, Read::Offset };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, Read kind )
    {
        FoldDirectReadFixture ordinary( bits );
        ordinary.config.fold_branches = false;
        ordinary.reader( kind );
        FoldDirectReadFixture folded( bits );
        folded.reader( kind );
        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted
        } );
        ordinary.check_completed();
        folded.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.executor->num_states(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.state().depth,
            .expected = ordinary.state().depth
        } );
    } );
}

SYMSALA_TEST( branch_folding_is_opt_in )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        BranchFoldFixture f( bits );
        f.config.fold_branches = ExecConfig{}.fold_branches;
        f.diamond();

        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( scalar_diamonds )
{
    struct Case
    {
        std::string_view name;
        Opcode opcode;
        Modifier modifier;
        u32 source;
        u32 target;
        u64 left;
        u64 right;
        u64 expected_left;
        u64 expected_right;
    };
    const std::array cases =
    {
        Case{ "copy", Opcode::COPY, Modifier::NONE, 4, 4,
            0x12345678, 0x76543210, 0x12345678, 0x76543210 },
        Case{ "and", Opcode::AND, Modifier::NONE, 4, 4, 0x12345678, 0x76543210, 0, 0 },
        Case{ "or", Opcode::OR, Modifier::NONE, 4, 4,
            0x12345678, 0x76543210, 0x1234567b, 0x76543213 },
        Case{ "xor", Opcode::XOR, Modifier::NONE, 4, 4,
            0x12345678, 0x76543210, 0x1234567b, 0x76543213 },
        Case{ "shl", Opcode::SHL, Modifier::NONE, 4, 4, 1, 2, 8, 16 },
        Case{ "lshr", Opcode::SHR, Modifier::UNSIGNED, 4, 4,
            0x80000000, 0x7fffffff, 0x10000000, 0x0fffffff },
        Case{ "ashr", Opcode::SHR, Modifier::SIGNED, 4, 4,
            0x80000000, 0x7fffffff, 0xf0000000, 0x0fffffff },
        Case{ "sext", Opcode::EXTEND, Modifier::SIGNED, 1, 4, 0x80, 0x7f, 0xffffff80, 0x7f },
        Case{ "zext", Opcode::EXTEND, Modifier::UNSIGNED, 1, 4, 0x80, 0x7f, 0x80, 0x7f },
        Case{ "truncate", Opcode::TRUNCATE, Modifier::UNSIGNED, 4, 1,
            0xabcdef80, 0x1234567f, 0x80, 0x7f },
        Case{ "p2i", Opcode::P2I, Modifier::UNSIGNED, 8, 4,
            0x12345678abcdef80, 0x123456780102037f, 0xabcdef80, 0x0102037f },
        Case{ "i2p", Opcode::I2P, Modifier::UNSIGNED, 4, 8,
            0xabcdef80, 0x0102037f, 0xabcdef80, 0x0102037f },
        Case{ "signed p2i widens without sign extension", Opcode::P2I, Modifier::SIGNED, 4, 8,
            0x80000000, 0xffffffff, 0x80000000, 0xffffffff },
        Case{ "signed i2p widens without sign extension", Opcode::I2P, Modifier::SIGNED, 4, 8,
            0x80000000, 0xffffffff, 0x80000000, 0xffffffff },
        Case{ "same-width p2i", Opcode::P2I, Modifier::SIGNED, 4, 4,
            0x80000000, 0xffffffff, 0x80000000, 0xffffffff },
    };
    const std::array modes = { false, true };

    for_subtests( combinations( pointer_widths, cases, modes ),
        [ & ]( u32 pointer_bits, const Case &entry, bool fold )
    {
        BranchFoldFixture f( pointer_bits );

        f.config.fold_branches = fold;
        f.diamond( entry.opcode, entry.modifier, entry.source, entry.target, true,
            entry.left, entry.right, entry.expected_left, entry.expected_right );
        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = fold ? 1u : 2u,
        } );
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.inputs.size(),
                .expected = 1u,
            } );
        }
    } );
}

SYMSALA_TEST( bounded_sequences_and_phi_edges )
{
    const std::array modes = { false, true };
    for_subtests( combinations( pointer_widths, modes ),
        [ & ]( u32 pointer_bits, bool edge_copies )
    {
        BranchFoldFixture ordinary( pointer_bits );
        BranchFoldFixture folded( pointer_bits );
        ordinary.config.fold_branches = false;
        ordinary.extended_diamond( edge_copies );
        folded.extended_diamond( edge_copies );

        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.executor->num_states(),
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.executor->num_states(),
            .expected = 1u
        } );
        folded.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.state().depth,
            .expected = ordinary.state().depth
        } );
    } );
}

SYMSALA_TEST( constant_sources )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        BranchFoldFixture f( pointer_bits );

        const auto shape = f.diamond();
        const auto left = f.constant( 0x12345678, 4 );
        const auto right = f.constant( 0x76543210, 4 );
        Instr copy;
        copy.set_opcode( Opcode::COPY );
        copy.push_back_operand( 4, Descriptor::LOCAL );
        copy.push_back_operand( left, Descriptor::CONSTANT );
        f.program.function_ref( shape.main ).basic_block_ref( shape.left )
            .assign_instruction( 0, copy );
        Instr other;
        other.set_opcode( Opcode::COPY );
        other.push_back_operand( 4, Descriptor::LOCAL );
        other.push_back_operand( right, Descriptor::CONSTANT );
        f.program.function_ref( shape.main ).basic_block_ref( shape.right )
            .assign_instruction( 0, other );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( incoming_destination_value )
{
    const std::array modes = { false, true };

    for_subtests( combinations( pointer_widths, modes ),
        [ & ]( u32 pointer_bits, bool fold )
    {
        BranchFoldFixture f( pointer_bits );

        f.config.fold_branches = fold;
        const auto shape = f.diamond( Opcode::COPY, Modifier::NONE,
            4, 4, true, 0x12345678, 0x76543210, 0x5a, 0x76543210 );
        Instr copy;
        copy.set_opcode( Opcode::COPY );
        copy.push_back_operand( 4, Descriptor::LOCAL );
        copy.push_back_operand( 4, Descriptor::LOCAL );
        f.program.function_ref( shape.main ).basic_block_ref( shape.left )
            .assign_instruction( 0, copy );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = fold ? 1u : 2u,
        } );
    } );
}

SYMSALA_TEST( path_cost_is_preserved )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        BranchFoldFixture ordinary( pointer_bits );
        BranchFoldFixture folded( pointer_bits );

        ordinary.config.fold_branches = false;
        ordinary.diamond();
        folded.diamond();
        const auto normal_result = ordinary.run();
        const auto folded_result = folded.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = normal_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded_result,
            .expected = normal_result,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.state( 0 ).depth,
            .expected = ordinary.state( 1 ).depth,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.state().depth,
            .expected = ordinary.state().depth,
        } );
        if constexpr ( Statistics::enabled )
        {
            SYMSALA_CHECK( folded.executor->statistics().eval.instructions
                < ordinary.executor->statistics().eval.instructions );
        }
    } );
}

SYMSALA_TEST( uninitialized_arm_falls_back )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        BranchFoldFixture f( pointer_bits );

        const auto shape = f.diamond( Opcode::COPY, Modifier::NONE, 4, 4, false );
        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        unsigned faults = 0;
        unsigned completed = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            if ( state.status() == exec::State::Status::Error )
            {
                ++faults;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->error.fault().kind,
                    .expected = mem::FaultKind::Uninitialized,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().loc.block,
                    .expected = shape.left,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.result_value( state, shape.output, 4 ).numeral_u64(),
                    .expected = 0x5au,
                } );
            }
            else
            {
                ++completed;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Completed,
                } );
            }
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = faults,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = completed,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( unsupported_operation_falls_back )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        BranchFoldFixture f( pointer_bits );

        f.diamond( Opcode::ADD, Modifier::UNSIGNED, 4, 4, true, 1, 2, 4, 5 );
        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( visible_temporary_stores )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        BranchFoldFixture f( pointer_bits );

        const auto shape = f.diamond();
        const auto a = f.constant( 0x11, 4 );
        const auto b = f.constant( 0x22, 4 );
        auto &function = f.program.function_ref( shape.main );
        function.basic_block_ref( shape.left ).pop_back_instruction();
        function.basic_block_ref( shape.right ).pop_back_instruction();
        f.emit( shape.main, shape.left, Opcode::COPY, "lc", { 5, a } );
        f.emit( shape.main, shape.right, Opcode::COPY, "lc", { 5, b } );
        f.emit( shape.main, shape.left, Opcode::JUMP );
        f.emit( shape.main, shape.right, Opcode::JUMP );
        Instr observe;
        observe.set_opcode( Opcode::COPY );
        observe.push_back_operand( shape.output, Descriptor::STATIC );
        observe.push_back_operand( 5, Descriptor::LOCAL );
        function.basic_block_ref( shape.join ).assign_instruction( 0, observe );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        unsigned left = 0;
        unsigned right = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            const auto value = f.result_value( state, shape.output, 4 ).numeral_u64();
            left += value == 0x11;
            right += value == 0x22;
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = left,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = right,
            .expected = 1u
        } );
    } );
}

SYMSALA_TEST( calls_are_not_folded )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        BranchFoldFixture f( pointer_bits );

        const auto shape = f.diamond( Opcode::COPY, Modifier::NONE,
            4, 4, true, 1, 2, 0x5a, 0x5a );
        const auto callee = f.external( "__VERIFIER_nondet_bool", { f.pointer_bytes() } );
        Instr call;
        call.set_opcode( Opcode::CALL );
        call.push_back_operand( callee, Descriptor::FUNCTION );
        call.push_back_operand( 1, Descriptor::LOCAL );
        f.program.function_ref( shape.main ).basic_block_ref( shape.left )
            .assign_instruction( 0, call );
        f.program.function_ref( shape.main ).basic_block_ref( shape.right )
            .assign_instruction( 0, call );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.inputs.size(),
                .expected = 2u,
            } );
        }
    } );
}

SYMSALA_TEST( distinct_joins_fall_back )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        BranchFoldFixture f( pointer_bits );

        const auto shape = f.diamond();
        const auto exit = f.block( shape.main );
        f.emit( shape.main, exit, Opcode::RET );
        f.program.function_ref( shape.main ).basic_block_ref( shape.left )
            .successor_ref( 0 ) = exit;

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( probe_rejections_are_inert )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        EvaluatorFixture f( { 4 }, {}, pointer_bits );

        const auto base = f.local( 0 );
        const auto before = f._stats.solver.queries;
        const auto states = f.states.states().size();
        const auto zero = f.ctx.bv_zero( pointer_bits );
        const auto value = f.ctx.bv_val( 17, 32 );
        SYMSALA_CHECK( !f.memory->probe_load( *f.state, base, 4 ) );
        SYMSALA_CHECK( !f.memory->probe_store( *f.state, zero, 4, value ) );
        f.set_local( 0, 17 );
        const auto condition = f.ctx.fresh( "valid", f.ctx.bool_sort() );
        const auto guarded = ite( condition, base, zero );
        SYMSALA_CHECK( !f.memory->probe_load( *f.state, guarded, 4 ) );
        SYMSALA_CHECK( !f.memory->probe_store( *f.state, guarded, 4, value ) );
        const auto readonly = f.memory->allocate( *f.state, mem::AllocRequest{
            .size = f.ctx.bv_val( 4, pointer_bits ),
            .contents = mem::InitialContents::Zero,
            .permissions = { .write = false },
        } );
        SYMSALA_CHECK( !f.memory->probe_store( *f.state, readonly, 4, value ) );
        const auto freed = f.memory->allocate( *f.state, mem::AllocRequest{
            .size = f.ctx.bv_val( 4, pointer_bits ),
            .contents = mem::InitialContents::Zero,
        } );
        f.memory->deallocate( *f.state, freed );
        SYMSALA_CHECK( !f.memory->probe_load( *f.state, freed, 4 ) );
        SYMSALA_CHECK( !f.memory->probe_store( *f.state, freed, 4, value ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = states,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f._stats.solver.queries,
            .expected = before,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, base, 4 ).numeral_u64(),
            .expected = 17u,
        } );
    } );
}

SYMSALA_TEST( probe_snapshots )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        EvaluatorFixture f( { 4 }, {}, pointer_bits );

        f.set_local( 0, 0x12345678 );
        const auto base = f.local( 0 );
        const auto shifted = base + f.ctx.bv_val( 1, pointer_bits );
        const auto states = f.states.states().size();
        const auto before = f._stats.solver.queries;
        const auto loaded = f.memory->probe_load( *f.state, shifted, 2 );
        auto stored = f.memory->probe_store( *f.state, shifted, 2, f.ctx.bv_val( 0xabcd, 16 ) );

        SYMSALA_CHECK( loaded );
        SYMSALA_CHECK( stored );
        SYMSALA_CHECK_EQUAL( {
            .actual = loaded->numeral_u64(),
            .expected = 0x3456u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, base, 4 ).numeral_u64(),
            .expected = 0x12345678u,
        } );
        const auto address = *base.numeral_u64();
        const auto &data = mem::memory_data( static_cast< const mem::State & >( *stored ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = data.storage.read( address + 1 ).value.numeral_u64(),
            .expected = 0xcdu,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = states,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f._stats.solver.queries,
            .expected = before,
        } );
    } );
}

} // namespace sala::sym::test
