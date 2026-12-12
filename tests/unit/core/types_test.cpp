#include "core/types.hpp"
#include "framework.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( shared_reference_ownership )
{
    auto owner = make_ref< int >( 37 );
    SYMSALA_CHECK_TYPE( ref< int >, owner );
    SYMSALA_CHECK( owner.unique() );

    auto copy = owner;
    SYMSALA_CHECK( !owner.unique() );
    SYMSALA_CHECK( copy.get() == owner.get() );

    *copy = 13;
    SYMSALA_CHECK_EQUAL( {
        .actual = *owner,
        .expected = 13
    } );

    owner.reset();
    SYMSALA_CHECK( copy.unique() );
    SYMSALA_CHECK_EQUAL( {
        .actual = *copy,
        .expected = 13
    } );
}

SYMSALA_TEST( shared_factory_forwards_move_only_arguments )
{
    auto value = make_ptr< int >( 41 );
    auto owner = make_ref< ptr< int > >( std::move( value ) );

    SYMSALA_CHECK_TYPE( ref< ptr< int > >, owner );
    SYMSALA_CHECK( !value );
    SYMSALA_CHECK_EQUAL( {
        .actual = **owner,
        .expected = 41
    } );

    ref< int > adopted( make_ptr< int >( 7 ) );
    auto copy = adopted;
    adopted.reset();

    SYMSALA_CHECK_EQUAL( {
        .actual = *copy,
        .expected = 7
    } );
}

} // namespace sala::sym::test
