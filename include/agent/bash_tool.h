#pragma once

#include "agent/process_runner.h"
#include "agent/tool.h"

#include <string>

namespace agent {

[[nodiscard]] Tool make_bash_tool(ProcessRunner runner,
                                  std::string default_working_directory = {});

}  // namespace agent
