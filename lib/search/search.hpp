#pragma once

#include "search/types.hpp"
#include "exec/state.hpp"

#include <string_view>


namespace sala::sym
{

struct SearchConfig;

struct Searcher
{
    virtual ~Searcher() = default;

    virtual void start( exec::State &initial ) = 0;

    virtual opt< u32 > take() = 0;
    virtual void update( const exec::State &parent, view< exec::State * > successors ) = 0;

    virtual bool empty() const = 0;
    virtual u64 size() const = 0;
};


ptr< Searcher > make_searcher( const SearchConfig &config,
    const Program &program, std::string_view target,
    const exec::StateManager &states );

} // namespace sala::sym
