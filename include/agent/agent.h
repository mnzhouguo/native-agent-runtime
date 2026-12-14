#pragma once

#include "agent/config.h"
#include "agent/model_client.h"
#include "agent/result.h"
#include "agent/session.h"
#include "agent/tool.h"

#include <string>

namespace agent {

class Agent {
public:
    Agent(ModelClient& model, ToolRegistry& tools, AgentConfig config = {});

    [[nodiscard]] Result<std::string> run(const std::string& user_input);
    [[nodiscard]] const Context& context() const noexcept;
    [[nodiscard]] const std::string& last_session_path() const noexcept;
    [[nodiscard]] const std::string& transcript_path() const noexcept;

private:
    ModelClient* model_;
    ToolRegistry* tools_;
    AgentConfig config_;
    Session session_;
};

}  // namespace agent
