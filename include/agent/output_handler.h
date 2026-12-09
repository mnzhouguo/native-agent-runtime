#pragma once

#include "agent/process_runner.h"

#include <string>

namespace agent {

[[nodiscard]] std::string format_process_output(const ProcessOutput& output);

}  // namespace agent
