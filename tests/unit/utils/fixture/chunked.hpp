#pragma once

#include <stdexcept>

namespace sala::sym::test
{

struct CopyRecord
{
    inline static unsigned copies = 0;
    inline static bool fail = false;
    unsigned value = 0;

    explicit CopyRecord( unsigned value ) : value( value ) {}
    CopyRecord( CopyRecord && ) noexcept = default;
    CopyRecord &operator=( const CopyRecord & ) = default;

    CopyRecord( const CopyRecord &other ) : value( other.value )
    {
        if ( fail )
            throw std::runtime_error( "record copy" );

        ++copies;
    }
};

} // namespace sala::sym::test
