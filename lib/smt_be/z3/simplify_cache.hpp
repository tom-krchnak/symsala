#pragma once

#include <z3++.h>

#include <array>
#include <optional>
#include <utility>


namespace sala::sym::smt
{

struct Z3SimplifyCache
{
    explicit Z3SimplifyCache( z3::context &ctx ) : _ctx( ctx ) {}

    z3::expr rewrite( Z3_ast ast )
    {
        auto &slot = _slots[ Z3_get_ast_id( _ctx, ast ) % _slots.size() ];
        if ( slot && static_cast< Z3_ast >( slot->key ) == ast )
            return slot->result;

        z3::expr key( _ctx, ast );
        auto result = key.simplify();
        slot.emplace( std::move( key ), result );

        return result;
    }

private:

    struct Entry { z3::expr key, result; };

    z3::context &_ctx;
    std::array< std::optional< Entry >, 4'096 > _slots;
};

} // namespace sala::sym::smt
