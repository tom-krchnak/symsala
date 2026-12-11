#include "mem/memory.hpp"
#include "expr/context.hpp"
#include "smt/context.hpp"
#include "utils/chunked.hpp"
#include "core/fixture/header_boundary.hpp"

#include <type_traits>


namespace sala::sym::test
{

static_assert( !CompleteType< sala::Program >,
    "low-level memory, expression, SMT, and utility headers must not import SALA IR" );
static_assert( !CompleteType< sala::Instruction > );
static_assert( !CompleteType< ExecConfig >,
    "low-level memory must not import application configuration" );
static_assert( std::is_constructible_v< mem::Memory, Expr::Context &, TargetLayout > );
static_assert( std::is_constructible_v< mem::Memory, Expr::Context & > );

} // namespace sala::sym::test
