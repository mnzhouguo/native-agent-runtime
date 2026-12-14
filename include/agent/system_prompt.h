#pragma once

#include <string>
#include <string_view>

namespace agent {

[[nodiscard]] std::string load_prompt(const char* filename);
[[nodiscard]] std::string_view default_system_prompt();

}  // namespace agent
