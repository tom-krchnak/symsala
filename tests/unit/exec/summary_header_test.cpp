#include "exec/summary.hpp"

#include <type_traits>


namespace sala::sym::exec
{

struct State;
struct StateManager;
struct Executor;

} // namespace sala::sym::exec

namespace sala::sym::test
{

template< typename T >
concept CompleteSummaryDependency = requires { sizeof( T ); };

static_assert( !CompleteSummaryDependency< exec::State > );
static_assert( !CompleteSummaryDependency< exec::StateManager > );
static_assert( !CompleteSummaryDependency< exec::Executor > );
static_assert( std::is_copy_constructible_v< exec::RunSummary > );
static_assert( std::is_nothrow_move_constructible_v< exec::TerminalRecord > );
static_assert( std::is_same_v< decltype( exec::TerminalRecord::location ),
    opt< ProgramLocation > > );

} // namespace sala::sym::test
