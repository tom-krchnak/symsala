#pragma once

#include "core/config.hpp"

#include <iosfwd>


namespace sala::sym
{

bool run_program( Program, const ExecConfig &, std::ostream &out,
    std::ostream &err, bool verbose = false );

} // namespace sala::sym
