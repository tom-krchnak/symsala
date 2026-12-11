#include "core/external_symbol.hpp"
#include "core/fixture/header_boundary.hpp"


namespace sala::sym
{
struct ConcreteTestCase;
namespace exec { struct State; }
namespace smt { struct Context; }
}

namespace sala::sym::test
{

static_assert( !CompleteType< sala::Program > );
static_assert( !CompleteType< sala::Instruction > );
static_assert( !CompleteType< ExecConfig > );
static_assert( !CompleteType< ConcreteTestCase > );
static_assert( !CompleteType< exec::State > );
static_assert( !CompleteType< smt::Context > );

} // namespace sala::sym::test
