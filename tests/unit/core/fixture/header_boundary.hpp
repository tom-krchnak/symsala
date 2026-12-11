#pragma once

namespace sala
{
struct Program;
struct Instruction;
}

namespace sala::sym
{
struct ExecConfig;
}

namespace sala::sym::test
{

template< typename T >
concept CompleteType = requires { sizeof( T ); };

} // namespace sala::sym::test
