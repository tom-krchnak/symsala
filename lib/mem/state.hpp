#pragma once

#include "core/types.hpp"


namespace sala::sym::mem
{

using ScopeId  = u64;
using ObjectId = u64;

struct Data;

struct State
{
    State();
    explicit State( ptr< Data > data );

    ~State();
    State( const State & );
    State &operator=( const State & );
    State( State && ) noexcept;
    State &operator=( State && ) noexcept;

    [[nodiscard]] bool has_storage() const { return _data != nullptr; }

private:

    friend Data &memory_data( State & );
    friend const Data &memory_data( const State & );

    ptr< Data > _data;
};

} // namespace sala::sym
