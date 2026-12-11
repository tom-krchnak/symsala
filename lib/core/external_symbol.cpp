#include "core/external_symbol.hpp"


namespace sala::sym
{

ExternalSymbol describe_external( std::string_view name )
{
    using Kind = ExternalSymbol::Kind;

    struct Entry
    {
        std::string_view name;
        ExternalSymbol symbol;
    };

    static constexpr Entry symbols[] =
    {
        { "__VERIFIER_nondet_int", { Kind::ScalarInput, InputType::Int, false } },
        { "__VERIFIER_nondet_uint", { Kind::ScalarInput, InputType::UInt, false } },
        { "__VERIFIER_nondet_u32", { Kind::ScalarInput, InputType::UInt, false } },
        { "__VERIFIER_nondet_char", { Kind::ScalarInput, InputType::Char, false } },
        { "__VERIFIER_nondet_uchar", { Kind::ScalarInput, InputType::UChar, false } },
        { "__VERIFIER_nondet_bool", { Kind::ScalarInput, InputType::Bool, false } },
        { "__VERIFIER_nondet_short", { Kind::ScalarInput, InputType::Short, false } },
        { "__VERIFIER_nondet_ushort", { Kind::ScalarInput, InputType::UShort, false } },
        { "__VERIFIER_nondet_long", { Kind::ScalarInput, InputType::Long, false } },
        { "__VERIFIER_nondet_ulong", { Kind::ScalarInput, InputType::ULong, false } },
        { "__VERIFIER_nondet_size_t", { Kind::ScalarInput, InputType::SizeT, false } },
        { "__VERIFIER_nondet_ulonglong", { Kind::ScalarInput, InputType::ULongLong, false } },
        { "__VERIFIER_nondet_uint128", { Kind::ScalarInput, InputType::UInt128, false } },
        { "__VERIFIER_nondet_float", { Kind::ScalarInput, InputType::Float, false } },
        { "__VERIFIER_nondet_double", { Kind::ScalarInput, InputType::Double, false } },
        { "__VERIFIER_nondet_memory", { Kind::MemoryInput } },
        { "abort", { Kind::Abort, {}, false } },
        { "__assert_fail", { Kind::AssertFail, {}, false } },
        { "exit", { Kind::Exit, {}, false } },
        { "__llvm_intrinsic__is_fpclass_32", { Kind::FpClass32 } },
        { "__llvm_intrinsic__is_fpclass_64", { Kind::FpClass64 } },
        { "calloc", { Kind::Calloc } },
        { "realloc", { Kind::Realloc } },
        { "puts", { Kind::Puts } },
        { "printf", { Kind::Printf } },
        { "strcpy", { Kind::Strcpy } },
        { "strncpy", { Kind::Strncpy } },
        { "memcmp", { Kind::Memcmp } },
        { "strlen", { Kind::Strlen } },
        { "strchr", { Kind::Strchr } },
        { "strrchr", { Kind::Strrchr } },
        { "strcmp", { Kind::Strcmp } },
        { "strncmp", { Kind::Strncmp } },
        { "strstr", { Kind::Strstr } },
    };

    for ( const auto &entry : symbols )
    {
        if ( entry.name == name )
            return entry.symbol;
    }

    return {};
}

} // namespace sala::sym
