// Everything about one process, as readings from the catalogue.
#pragma once
#include "core/metrics.h"
#include "core/process/handle.h"

#include <string>
#include <vector>

namespace argussweep {

// The same code runs in the user's service and in the administrator helper; only what Linux allows differs.
// A value Linux refuses comes back as NeedsAdmin.
[[nodiscard]] std::vector<Reading> readProcessDetails(const std::string& proc, const ProcessHandle& process);

}  // namespace argussweep
