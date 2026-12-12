#pragma once

#include "autodiag/monitor.hpp"

namespace autodiag {
int runTerminal(const MonitorSettings& settings, VehicleFamily family,
                const std::string& csv, const std::string& report);
}
