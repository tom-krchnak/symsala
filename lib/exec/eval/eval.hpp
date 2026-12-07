#pragma once

#include "core/program.hpp"
#include "core/statistics.hpp"
#include "exec/eval/outcome.hpp"
#include "exec/mem/memory.hpp"

namespace sala::sym::exec::eval
{

struct Evaluator
{
    Evaluator( const Program &program, MemoryAccess &memory, EvalStatistics &stats )
        : _program( program )
        , _memory( memory )
        , _ctx( memory.ctx() )
        , _stats( stats )
    {}

    Outcomes step( State & );

private:

    const Program &_program;
    MemoryAccess &_memory;

    Expr::Context &_ctx;

    EvalStatistics &_stats;

    using Values = std::vector< Expr >;
    struct OperandPath
    {
        State *state;
        Values values;
    };


    u64 operand_size( const State &, const Instr &, u64 ) const;
    Expr operand_address( const State &, const Instr &, u64 ) const;
    Expr destination_address( const State &, const Instr & ) const;

    std::vector< OperandPath > read_operands( State &, const Instr &,
        u64 first, u64 end, Outcomes & );
    void read_operand( const OperandPath &, const Instr &, u64 operand,
        std::vector< OperandPath > &next, Outcomes & );

    void evaluate( State &, const Instr &, Values &, Outcomes & );

    void write( State &, const Instr &, const Expr &, Outcomes & );
    void load( State &, const Instr &, const Expr &, Outcomes & );

    void allocate( State &, const Instr &, mem::AllocRequest,
        const Expr &failure_guard, Outcomes & );
    void allocate_aligned_heap( State &, const Instr &,
        const Expr &alignment, const Expr &size, Outcomes & );
    void allocate_stack( State &, const Instr &,
        const Expr &count, const Expr &size, Outcomes & );
    void save_stack( State &, const Instr &, Outcomes & );

    Expr::Sort floating_sort( u32 width );
    Expr floating_arithmetic( Opcode, const Expr &, const Expr & );
    Expr floating_compare( const Instr &, const Expr &, const Expr & );
    Expr integer_to_floating( const State &, const Instr &, const Expr & );
    FloatToInt floating_to_integer( const State &, const Instr &, const Expr & );

    QueryResult< Expr > quotient( const State &, const Expr &, const Expr &, Expr::Op );
    Expr conversion( const State &, const Instr &, const Expr &, Opcode );
};

} // namespace sala::sym::exec::eval
