#pragma once

#include <z3++.h>

#include <cstdint>
#include <optional>
#include <unordered_set>
#include <vector>


namespace sala::sym::smt
{

inline std::optional< z3::model > division_seed_model(
    const z3::expr_vector &assertions )
{
    constexpr unsigned max_nodes = 384;
    constexpr unsigned max_variables = 64;
    if ( assertions.empty() || assertions.size() > 32 )
        return {};

    auto &ctx = assertions.ctx();
    z3::expr_vector variables( ctx );
    std::unordered_set< unsigned > seen;
    std::vector< z3::expr > queue;
    unsigned remaining_work = max_nodes - assertions.size();
    for ( const auto &assertion : assertions )
        queue.push_back( assertion );

    bool division = false;
    while ( !queue.empty() )
    {
        auto expr = std::move( queue.back() );
        queue.pop_back();
        if ( !seen.insert( expr.id() ).second )
            continue;

        const bool unsupported = seen.size() > max_nodes || !expr.is_app()
            || ( !expr.is_bool() && !expr.is_bv() );

        if ( unsupported )
            return {};

        const auto kind = expr.decl().decl_kind();
        if ( kind == Z3_OP_UNINTERPRETED )
        {
            const bool unsupported_variable = !expr.is_const() || !expr.is_bv()
                || expr.get_sort().bv_size() > 64
                || variables.size() == max_variables;

            if ( unsupported_variable )
                return {};

            variables.push_back( expr );
        }

        division |= kind == Z3_OP_BSDIV || kind == Z3_OP_BSDIV_I;
        const auto children = expr.num_args();
        if ( children > remaining_work )
            return {};

        remaining_work -= children;
        for ( unsigned i = 0; i < children; ++i )
            queue.push_back( expr.arg( i ) );
    }

    if ( !division || variables.empty() )
        return {};

    std::uint64_t random = 0x9e3779b97f4a7c15ull;
    auto next = [ & ]
    {
        random ^= random >> 12;
        random ^= random << 25;
        random ^= random >> 27;
        return random * 0x2545f4914f6cdd1dull;
    };

    for ( unsigned sample = 0; sample < 8; ++sample )
    {
        z3::expr_vector constants( ctx );
        for ( const auto &var : variables )
        {
            const auto width = var.get_sort().bv_size();
            std::uint64_t word = sample < 2 ? sample : next();
            if ( width < 64 )
                word &= ( std::uint64_t( 1 ) << width ) - 1;
            constants.push_back( ctx.bv_val( word, width ) );
        }

        bool valid = true;
        for ( auto assertion : assertions )
        {
            if ( !assertion.substitute( variables, constants )
                    .simplify().is_true() )
            {
                valid = false;
                break;
            }
        }

        if ( !valid )
            continue;

        z3::model model( ctx );
        for ( unsigned i = 0; i < variables.size(); ++i )
        {
            auto symbol = variables[ i ].decl();
            auto value = constants[ i ];
            model.add_const_interp( symbol, value );
        }

        return model;
    }

    return {};
}

} // namespace sala::sym::smt
