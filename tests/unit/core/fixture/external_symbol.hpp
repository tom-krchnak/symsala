#pragma once

#include "core/external_symbol.hpp"

#include <array>


namespace sala::sym::test
{

struct ExternalSymbolCase
{
    const char *name;
    ExternalSymbol::Kind kind;
    opt< InputType > input_type;
    bool may_observe_memory = true;
};

constexpr static auto scalar_kind = ExternalSymbol::Kind::ScalarInput;

inline constexpr ExternalSymbolCase external_symbol_cases[] =
{
    { "__VERIFIER_nondet_int", scalar_kind, InputType::Int, false },
    { "__VERIFIER_nondet_uint", scalar_kind, InputType::UInt, false },
    { "__VERIFIER_nondet_u32", scalar_kind, InputType::UInt, false },
    { "__VERIFIER_nondet_char", scalar_kind, InputType::Char, false },
    { "__VERIFIER_nondet_uchar", scalar_kind, InputType::UChar, false },
    { "__VERIFIER_nondet_bool", scalar_kind, InputType::Bool, false },
    { "__VERIFIER_nondet_short", scalar_kind, InputType::Short, false },
    { "__VERIFIER_nondet_ushort", scalar_kind, InputType::UShort, false },
    { "__VERIFIER_nondet_long", scalar_kind, InputType::Long, false },
    { "__VERIFIER_nondet_ulong", scalar_kind, InputType::ULong, false },
    { "__VERIFIER_nondet_size_t", scalar_kind, InputType::SizeT, false },
    { "__VERIFIER_nondet_ulonglong", scalar_kind, InputType::ULongLong, false },
    { "__VERIFIER_nondet_uint128", scalar_kind, InputType::UInt128, false },
    { "__VERIFIER_nondet_float", scalar_kind, InputType::Float, false },
    { "__VERIFIER_nondet_double", scalar_kind, InputType::Double, false },
    { "__VERIFIER_nondet_memory", ExternalSymbol::Kind::MemoryInput, {} },
    { "abort", ExternalSymbol::Kind::Abort, {}, false },
    { "__assert_fail", ExternalSymbol::Kind::AssertFail, {}, false },
    { "exit", ExternalSymbol::Kind::Exit, {}, false },
    { "__llvm_intrinsic__is_fpclass_32", ExternalSymbol::Kind::FpClass32, {} },
    { "__llvm_intrinsic__is_fpclass_64", ExternalSymbol::Kind::FpClass64, {} },
    { "calloc", ExternalSymbol::Kind::Calloc, {} },
    { "realloc", ExternalSymbol::Kind::Realloc, {} },
    { "puts", ExternalSymbol::Kind::Puts, {} },
    { "printf", ExternalSymbol::Kind::Printf, {} },
    { "strcpy", ExternalSymbol::Kind::Strcpy, {} },
    { "strncpy", ExternalSymbol::Kind::Strncpy, {} },
    { "memcmp", ExternalSymbol::Kind::Memcmp, {} },
    { "strlen", ExternalSymbol::Kind::Strlen, {} },
    { "strchr", ExternalSymbol::Kind::Strchr, {} },
    { "strrchr", ExternalSymbol::Kind::Strrchr, {} },
    { "strcmp", ExternalSymbol::Kind::Strcmp, {} },
    { "strncmp", ExternalSymbol::Kind::Strncmp, {} },
    { "strstr", ExternalSymbol::Kind::Strstr, {} },
};

inline constexpr std::array unknown_external_symbols =
{
    "",
    "unknown",
    "__VERIFIER_nondet_",
    "__VERIFIER_nondet_int_extra",
    "__VERIFIER_nondet_memory_extra",
    "__VERIFIER_nondet_u64",
    "__VERIFIER_nondet_uint128_extra",
    "__VERIFIER_nondet_float_extra",
    "__VERIFIER_nondet_double_extra",
    "Abort",
    "exit_extra",
    "printf_extra",
    " __VERIFIER_nondet_uint",
    "__VERIFIER_nondet_uint "
};

} // namespace sala::sym::test
