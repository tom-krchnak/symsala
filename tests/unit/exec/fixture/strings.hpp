#pragma once

#include "exec/fixture/compare.hpp"

#include <string_view>


namespace sala::sym::test
{

struct StringsFixture : CompareFixture
{
    using CompareFixture::CompareFixture;

    u32 string_function( const std::string &name )
    {
        const auto ptr = pointer_bytes();
        if ( name == "strlen" )
            return external( name, { ptr, ptr } );

        if ( name == "strchr" || name == "strrchr" )
            return external( name, { ptr, ptr, 4 } );

        if ( name == "strncmp" || name == "strncpy" )
            return external( name, { ptr, ptr, ptr, ptr } );

        return external( name, { ptr, ptr, ptr } );
    }

    u32 text( std::string_view bytes )
    {
        const auto id = static_cast< u32 >( program.constants().size() );
        auto &value = program.push_back_constant();

        for ( const unsigned char byte : bytes )
            value.push_back_byte( byte );

        value.push_back_byte( 0 );
        return id;
    }
};

} // namespace sala::sym::test
