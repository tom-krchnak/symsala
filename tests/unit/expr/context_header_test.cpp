#include "expr/context.hpp"
#include "core/fixture/header_boundary.hpp"


namespace sala::sym::test
{

static_assert( !CompleteType< sala::Program > );
static_assert( !CompleteType< sala::Instruction > );
static_assert( !CompleteType< ExecConfig > );
static_assert( !CompleteType< smt::Context > );
static_assert( !CompleteType< smt::backend::Provider > );

} // namespace sala::sym::test
