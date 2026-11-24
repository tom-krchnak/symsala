#pragma once

#include "core/program.hpp"
#include "exec/eval/outcome.hpp"
#include "exec/mem/memory.hpp"
#include "expr/context.hpp"

namespace sala::sym::exec::eval
{

struct Evaluator
{
    Evaluator( const Program &program, MemoryAccess &memory )
        : _program( program ), _memory( memory ), _ctx( memory.ctx() )
    {}

    Result step( State &state );

private:

    ProgramView _program;
    MemoryAccess &_memory;
    Expr::Context &_ctx;

    u64 operand_size( const State &, const Instr &, u64 ) const;
    Expr operand_address( const State &, const Instr &, u64 ) const;
    Expr read_operand( State &, const Instr &, u64 );
    void write_operand( State &, const Instr &, u64, const Expr & );

    Result binary( State &, const Instr &, Expr::Op );
    Result divide( State &, const Instr &, Expr::Op );
    Result copy( State &, const Instr &, mem::OverlapPolicy );
    Result compare( State &, const Instr &, Expr::Op );
    Result convert( State &, const Instr &, Opcode );
};

} // namespace sala::sym::exec::eval
