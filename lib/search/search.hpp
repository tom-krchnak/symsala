#pragma once

#include "search/types.hpp"
#include "exec/state.hpp"


namespace sala::sym
{

struct Searcher
{
    virtual ~Searcher() = default;

    virtual void start( exec::State &initial ) = 0;

    virtual exec::State &take() = 0;
    virtual void update( const exec::State &parent, view< exec::State * > successors ) = 0;

    virtual bool empty() const = 0;
    virtual std::size_t size() const = 0;
};


ptr< Searcher > make_searcher( const SearchConfig &config );

} // namespace sala::sym

