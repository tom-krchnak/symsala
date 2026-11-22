#include "exec.hpp"

namespace sala::sym
{

Executor::Executor( const Program &program, const ExecConfig &config )
    : _program( program )
    , _config( config )
    , _smt( config.solver.provider )
{}

RunResult Executor::run()
{
    return RunResult::Incomplete;
}

} // namespace sala::sym
