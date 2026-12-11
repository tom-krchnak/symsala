#include "core/types.hpp"
#include "core/fixture/header_boundary.hpp"

#include <type_traits>


namespace sala::sym::test
{

static_assert( !CompleteType< sala::Program >,
    "core/types.hpp must not import SALA IR definitions" );
static_assert( !CompleteType< sala::Instruction > );
static_assert( !CompleteType< ExecConfig > );
static_assert( std::is_same_v< u64, std::uint64_t > );
static_assert( std::is_same_v< ptr< int >, std::unique_ptr< int > > );
static_assert( std::is_same_v< ref< int >, std::shared_ptr< int > > );
static_assert( std::is_same_v< opt< int >, std::optional< int > > );
static_assert( std::is_same_v< view< int >, std::span< const int > > );

} // namespace sala::sym::test
