#pragma once

#include "core/types.hpp"
#include "sala/opcode_to_string.hpp"

#include <ostream>
#include <sstream>
#include <string>

namespace sala::sym::test
{

using Opcode     = Instr::Opcode;
using Modifier   = Instr::Modifier;
using Descriptor = Instr::Descriptor;

constexpr auto no_mod = Modifier::NONE;
constexpr auto  s_mod = Modifier::SIGNED;
constexpr auto  u_mod = Modifier::UNSIGNED;
constexpr auto  f_mod = Modifier::FLOATING;


inline std::ostream &operator <<( std::ostream &out, Modifier modifier )
{
    switch ( modifier )
    {
        case Modifier::NONE:     return out << "none";
        case Modifier::SIGNED:   return out << "signed";
        case Modifier::UNSIGNED: return out << "unsigned";
        case Modifier::FLOATING: return out << "floating";
        default: UNREACHABLE();
    }
}

inline std::ostream &operator <<( std::ostream &out, Opcode opcode )
{
    return out << sala::instruction_opcode_to_string( opcode );
}

template< typename... Args >
std::string concat( Args &&... args )
{
    std::ostringstream out;
    ( out << ... << args );
    return out.str();
}

} // namespace sala::sym::test


