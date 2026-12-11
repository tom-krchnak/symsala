#include "mem/state.hpp"
#include "mem/memory.hpp"
#include "fixture/state_header.hpp"
#include "fixture/combinations.hpp"

#include <type_traits>


namespace sala::sym::mem
{

struct Allocator;
struct ByteStorage;
struct SparsePageStorage;
struct ArrayStorage;

} // namespace sala::sym::mem

namespace sala::sym::test
{
namespace
{

template< typename T >
concept Complete = requires { sizeof( T ); };

static_assert( !Complete< mem::Data > );
static_assert( !Complete< mem::Allocator > );
static_assert( !Complete< mem::ByteStorage > );
static_assert( !Complete< mem::SparsePageStorage > );
static_assert( !Complete< mem::ArrayStorage > );
static_assert( std::is_copy_constructible_v< mem::State > );
static_assert( std::is_copy_assignable_v< mem::State > );
static_assert( std::is_nothrow_move_constructible_v< mem::State > );
static_assert( std::is_nothrow_move_assignable_v< mem::State > );

} // namespace

SYMSALA_TEST( opaque_memory_states_support_empty_copy_move_and_destruction )
{
    mem::State empty;
    auto copy = empty;
    mem::State moved( std::move( copy ) );
    empty = moved;
    copy = std::move( moved );

    SYMSALA_CHECK( !empty.has_storage() );
    SYMSALA_CHECK( !copy.has_storage() );
    SYMSALA_CHECK( !moved.has_storage() );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, mem::memory_data( empty ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, mem::memory_data( std::as_const( empty ) ) );
}

SYMSALA_TEST( opaque_memory_states_share_and_detach_without_storage_definitions )
{
    for_subtests( combinations( pointer_widths ), [ & ]( u32 bits )
    {
        StateHeaderFixture f( bits );
        auto parent = f.memory.initial();
        const auto allocation = f.accept( parent, f.memory.allocate(
            f.memory.fork( parent ), mem::AllocRequest{
                .size = f.ctx.bv_one( bits ),
                .contents = mem::InitialContents::Zero } ) );
        auto child = parent;

        const auto *original = &mem::memory_data( std::as_const( parent ) );
        SYMSALA_CHECK( parent.has_storage() );
        SYMSALA_CHECK( child.has_storage() );
        SYMSALA_CHECK_EQUAL( {
            .actual = &mem::memory_data( std::as_const( child ) ),
            .expected = original,
        } );

        const auto *detached = &mem::memory_data( child );
        SYMSALA_CHECK( detached != original );
        SYMSALA_CHECK_EQUAL( {
            .actual = &mem::memory_data( child ),
            .expected = detached,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &mem::memory_data( std::as_const( parent ) ),
            .expected = original,
        } );

        f.accept( child, f.memory.store( f.memory.fork( child ), allocation.base,
            f.ctx.bv_val( 73, 8 ), mem::StoreSpec{
                .access = { .value_bits = 8, .byte_extent = 1,
                    .kind = mem::AccessKind::Write }, .enable = f.ctx.TRUE } ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( parent, allocation.base ),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( child, allocation.base ),
            .expected = 73u,
        } );

        auto copied = child;
        mem::State moved( std::move( copied ) );
        SYMSALA_CHECK( !copied.has_storage() );
        SYMSALA_CHECK( moved.has_storage() );
        copied = std::move( moved );
        SYMSALA_CHECK( !moved.has_storage() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( copied, allocation.base ),
            .expected = 73u,
        } );
    } );
}

} // namespace sala::sym::test
