#include "exec/attempt.hpp"
#include "core/fixture/header_boundary.hpp"


namespace sala::sym
{
namespace exec { struct Executor; struct MemoryAccess; struct Queries; }
namespace output { struct Session; }
namespace smt { struct Context; }
}

namespace sala::sym::test
{

static_assert( !CompleteType< ExecConfig > );
static_assert( !CompleteType< exec::Executor > );
static_assert( !CompleteType< exec::MemoryAccess > );
static_assert( !CompleteType< exec::Queries > );
static_assert( !CompleteType< output::Session > );
static_assert( !CompleteType< smt::Context > );

} // namespace sala::sym::test
