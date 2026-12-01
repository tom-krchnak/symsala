#pragma once

#include "trace/config.hpp"
#include "core/program.hpp"
#include "core/statistics.hpp"
#include "exec/state.hpp"
#include "exec/query/observer.hpp"

#include <memory>
#include <string_view>


namespace sala::sym::trace
{

struct Recorder final
    : public exec::StateManager::Observer
    , public exec::QueryObserver
{
    Recorder( const Config &, const Program &, std::string_view search,
        std::string_view target = {} );
    ~Recorder() noexcept;

    Recorder( const Recorder & ) = delete;
    Recorder &operator=( const Recorder & ) = delete;

    void created( const exec::State & ) noexcept override;
    void forked( const exec::State &, const exec::State & ) noexcept override;
    void transitioned( const exec::State &,
        exec::State::Status previous ) noexcept override;
    exec::QueryToken query_started( exec::QueryKind, view< Expr >,
        u64 assumptions ) noexcept override;
    void query( const exec::QueryObservation & ) noexcept override;

    void selected( const exec::State &, u64 pending_after ) noexcept;
    void enqueued( const exec::State &, u64 pending_after ) noexcept;
    void finish( std::string_view result, const Statistics &,
        std::string_view reason = {} ) noexcept;

    const char *error() const noexcept;

private:

    struct Impl;
    std::unique_ptr< Impl > _impl;
};

} // namespace sala::sym::trace
