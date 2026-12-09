#pragma once

#include "agent/config.h"
#include "agent/message.h"
#include "agent/model_client.h"
#include "agent/result.h"
#include "agent/tool.h"

#include <string>

namespace agent {

class Agent {
public:
    Agent(ModelClient& model, ToolRegistry& tools, AgentConfig config = {});

    [[nodiscard]] Result<std::string> run(const std::string& user_input);
    [[nodiscard]] const Context& context() const noexcept;

private:
    ModelClient* model_;
    ToolRegistry* tools_;
    AgentConfig config_;
    Context context_;
};

}  // namespace agent
