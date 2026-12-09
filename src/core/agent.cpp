#include "agent/agent.h"

#include <utility>

namespace agent {

Agent::Agent(ModelClient& model, ToolRegistry& tools, AgentConfig config)
    : model_(&model), tools_(&tools), config_(std::move(config)) {}

const Context& Agent::context() const noexcept {
    return context_;
}

}  // namespace agent
