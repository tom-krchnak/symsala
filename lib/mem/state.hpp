#pragma once

#include "core/types.hpp"


namespace sala::sym::mem
{

struct Data;

struct State
{
    State() = default;

    explicit State( ptr< Data > data );

    ~State() = default;

    State( const State & ) = default;
    State &operator=( const State & ) = default;

    State( State && ) noexcept = default;
    State &operator=( State && ) noexcept = default;

    [[nodiscard]] bool has_storage() const { return _data != nullptr; }

private:

    ref< Data > _data;

    friend Data &memory_data( State & );
    friend const Data &memory_data( const State & );

};

Data &memory_data( State & );
const Data &memory_data( const State & );

} // namespace sala::sym::mem
