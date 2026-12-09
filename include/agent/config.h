#pragma once

#include <cstddef>
#include <string>

namespace agent {

inline constexpr const char* kVersion = "0.2.0";

struct AgentConfig {
    std::string system_prompt;
    std::size_t max_steps = 8;
    std::string model;
};

}  // namespace agent
