#include "agent/agent.h"

#include <utility>

namespace agent {

Agent::Agent(ModelClient& model, ToolRegistry& tools, AgentConfig config)
    : model_(&model), tools_(&tools), config_(std::move(config)), session_(config_) {}

const Context& Agent::context() const noexcept {
    return session_.context();
}

const std::string& Agent::last_session_path() const noexcept {
    return session_.log_path();
}

const std::string& Agent::transcript_path() const noexcept {
    return session_.transcript_path();
}

}  // namespace agent

