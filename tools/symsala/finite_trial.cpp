#include "finite_trial.hpp"

#include "exec/exec.hpp"

#ifdef __linux__
#include <cerrno>
#include <chrono>
#include <csignal>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace sala::sym
{
namespace
{
#ifdef __linux__

struct ConfirmationLimits
{
    static constexpr rlim_t address_space_bytes = 768ULL << 20;
    static constexpr auto timeout = std::chrono::seconds( 20 );
    static constexpr useconds_t poll_interval_us = 10'000;
};

bool confirm( Program &program, const ExecConfig &config, const ConcreteTestCase &test )
{
    constexpr int confirmed = 73;
    struct sigaction action{};
    const bool can_wait_for_child = sigaction( SIGCHLD, nullptr, &action ) == 0
        && action.sa_handler == SIG_DFL && !( action.sa_flags & SA_NOCLDWAIT );
    if ( !can_wait_for_child )
        return false;

    const auto parent = getpid();
    const auto pid = fork();
    if ( pid < 0 )
        return false;

    if ( !pid )
    {
        struct rlimit mem;
        const bool child_setup_ok = prctl( PR_SET_PDEATHSIG, SIGKILL ) == 0
            && getppid() == parent && getrlimit( RLIMIT_AS, &mem ) == 0;
        if ( !child_setup_ok )
            _exit( 1 );

        mem.rlim_cur = std::min< rlim_t >(
            mem.rlim_cur, ConfirmationLimits::address_space_bytes );
        const struct rlimit core{ 0, 0 };
        const bool limits_set = setrlimit( RLIMIT_AS, &mem ) == 0
            && setrlimit( RLIMIT_CORE, &core ) == 0;
        if ( !limits_set )
            _exit( 1 );

        try
        {
            _exit( exec::Executor::confirms(
                std::move( program ), config, test ) ? confirmed : 1 );
        }
        catch ( ... )
        {
            _exit( 1 );
        }
    }

    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + ConfirmationLimits::timeout;

    while ( Clock::now() < deadline )
    {
        int status = 0;
        const auto done = waitpid( pid, &status, WNOHANG );
        if ( done == pid )
            return WIFEXITED( status ) && WEXITSTATUS( status ) == confirmed;

        const bool wait_failed = done < 0 && errno != EINTR;
        if ( wait_failed )
            return false;

        usleep( ConfirmationLimits::poll_interval_us );
    }

    kill( pid, SIGKILL );
    while ( waitpid( pid, nullptr, 0 ) < 0 && errno == EINTR )
        ;

    return false;
}

#endif // __linux__

} // namespace

opt< FiniteTrial > try_finite_input( Program &program, const ExecConfig &config )
{
#ifdef __linux__

    verify_config( config, program );
    const bool eligible = config.finite_input && config.analysis.cover_error_call()
        && !config.trace.enabled() && config.alloc_failure == AllocFail::Never;
    if ( !eligible )
        return {};

    const auto &target = config.analysis.coverage().target;
    FiniteTrial trial{ finite::probe( program, target ) };
    trial.confirmed = trial.probe.candidate
        && confirm( program, config, *trial.probe.candidate );

    return trial;
#else
    return {};
#endif // __linux__
}
} // namespace sala::sym
