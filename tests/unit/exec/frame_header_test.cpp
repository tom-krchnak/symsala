#include "exec/frame_stack.hpp"
#include "core/fixture/header_boundary.hpp"

#include <concepts>
#include <type_traits>


namespace sala::sym
{
namespace exec
{
struct State;
struct MemoryAccess;
struct Queries;
struct Executor;
}
namespace smt
{
struct Context;

namespace backend
{
struct Provider;
}
}
}

namespace sala::sym::test
{

static_assert( !CompleteType< ExecConfig > );
static_assert( !CompleteType< exec::State > );
static_assert( !CompleteType< exec::MemoryAccess > );
static_assert( !CompleteType< exec::Queries > );
static_assert( !CompleteType< exec::Executor > );
static_assert( !CompleteType< smt::Context > );
static_assert( !CompleteType< smt::backend::Provider > );
static_assert( std::is_aggregate_v< exec::Frame > );
static_assert( std::is_nothrow_copy_constructible_v< exec::Frame > );
static_assert( std::is_nothrow_move_constructible_v< exec::FrameStack > );
static_assert( std::is_nothrow_move_assignable_v< exec::FrameStack > );
static_assert( std::forward_iterator< exec::FrameStack::const_reverse_iterator > );

} // namespace sala::sym::test
