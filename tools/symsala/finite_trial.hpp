#pragma once

#include "core/config.hpp"
#include "search/finite/probe.hpp"

namespace sala::sym
{

struct FiniteTrial
{
    finite::ProbeResult probe;
    bool confirmed = false;
};

opt< FiniteTrial > try_finite_input( Program &, const ExecConfig & );

} // namespace sala::sym
