#pragma once

#include "search/finite/probe.hpp"

#include <array>
#include <chrono>

namespace sala::sym::finite::detail
{

struct Limits
{
    static constexpr auto probe_time = std::chrono::seconds( 3 );
    static constexpr u64 max_executed_instructions = 50'000'000;
    static constexpr u32 clock_check_interval = 1'024;

    static constexpr u32 max_functions = 128;
    static constexpr u32 max_entry_locals = 256;
    static constexpr u32 max_statics = 512;
    static constexpr u32 max_constant_bytes = 128;
    static constexpr u32 max_function_name_bytes = 256;
    static constexpr u32 max_function_locals = 16'384;
    static constexpr u32 max_slots = 98'304;
    static constexpr u32 max_blocks_per_function = 32'768;
    static constexpr u32 max_decoded_instructions = 120'000;
    static constexpr u32 max_callers = 12;
    static constexpr u32 max_domain_steps = 64;
    static constexpr u32 max_alphabet_size = 8;

    static constexpr u32 max_states = 8'192;
    static constexpr u32 max_transitions = 32'768;
    static constexpr u64 frontier_memory_bytes = 16u << 20;

    static constexpr u64 state_overhead_bytes = 128;
};

struct Decline
{
};
inline void require( bool ok )
{
    if ( !ok )
        throw Decline{};
}

using Clock = std::chrono::steady_clock;
using Key = std::vector< u64 >;
constexpr u64 pointer = u64{ 1 } << 32;
constexpr u64 undefined = pointer * 2;
constexpr u32 absent = UINT32_MAX;

struct Step
{
    Opcode op;
    bool sign;
    u8 count;
    std::array< u32, 5 > arg{};
    u32 no = 0, yes = 0;
};

struct Function
{
    u32 base, end;
    std::vector< u32 > blocks;
};

struct Machine
{
    Machine( const Program &, const std::string &target, ProbeResult & );
    void decode( u32 fn, const sala::BasicBlock &, const Instr &, bool last );
    void discover_domain();
    void search();

    enum Stop
    {
        Boundary,
        Target,
        End
    };

    Stop run();
    void enter( u32 fn );
    u32 pointee( u32 operand ) const;
    u64 binary( const Step & ) const;

    const Program &p;
    ProbeResult &result;

    const Clock::time_point deadline = Clock::now() + Limits::probe_time;
    u32 input_fn = absent;
    u32 target_fn = absent;
    u32 site = absent;
    u32 destination = absent;

    InputType type{};
    std::vector< u32 > alphabet;
    std::vector< Function > functions;
    std::vector< Step > code;

    std::vector< u8 > bytes;
    Key values;
    u32 constants = 0, ret = 0, boundary_end = 0;
    u32 pc = 0, fn = 0;
    std::vector< std::pair< u32, u32 > > callers;

private:

    void validate_program() const;
    void build_layout( const std::string &target );
    void classify_function( u32 function, const std::string &target );
    void build_code();
};

} // namespace sala::sym::finite::detail
