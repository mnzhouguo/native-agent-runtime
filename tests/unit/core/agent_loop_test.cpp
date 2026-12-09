#include "agent/agent.h"
#include "agent/model_client.h"

#include <gtest/gtest.h>

#include <deque>

namespace {

class ScriptedModelClient final : public agent::ModelClient {
public:
    explicit ScriptedModelClient(std::deque<agent::ModelResponse> responses)
        : responses_(std::move(responses)) {}

    agent::Result<agent::ModelResponse> complete(const agent::ModelRequest& request) override {
        requests_.push_back(request);
        if (responses_.empty()) {
            return agent::Result<agent::ModelResponse>::err("no scripted response left");
        }
        auto response = std::move(responses_.front());
        responses_.pop_front();
        return agent::Result<agent::ModelResponse>::ok(std::move(response));
    }

    const std::vector<agent::ModelRequest>& requests() const {
        return requests_;
    }

private:
    std::deque<agent::ModelResponse> responses_;
    std::vector<agent::ModelRequest> requests_;
};

}  // namespace

TEST(AgentLoopTest, RunsMultiToolRoundTripUntilFinalResponse) {
    ScriptedModelClient model({
        agent::ModelResponse{
            "",
            {
                agent::ToolCall{"call_1", "get_device_info", "{}"},
                agent::ToolCall{"call_2", "get_memory_usage", "{}"},
            },
        },
        agent::ModelResponse{"Device is Windows. Memory used: 4096MB.", {}},
    });

    agent::ToolRegistry registry;
    ASSERT_TRUE(registry
                    .register_tool(agent::Tool{
                        agent::ToolSpec{"get_device_info", "Get device info", "{}"},
                        [](const std::string&) {
                            return agent::Result<std::string>::ok(R"({"os":"Windows"})");
                        },
                    })
                    .is_ok());
    ASSERT_TRUE(registry
                    .register_tool(agent::Tool{
                        agent::ToolSpec{"get_memory_usage", "Get memory usage", "{}"},
                        [](const std::string&) {
                            return agent::Result<std::string>::ok(R"({"used_mb":4096})");
                        },
                    })
                    .is_ok());

    agent::Agent agent(model, registry, agent::AgentConfig{"You are a device assistant.", 4, "mock"});
    const auto result =
        agent.run("帮我查询当前设备的信息，并告诉我设备的内存使用情况。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    EXPECT_NE(result.value().find("4096"), std::string::npos);
    ASSERT_EQ(model.requests().size(), 2u);
    EXPECT_EQ(model.requests()[0].tools.size(), 2u);
    ASSERT_GE(model.requests()[1].messages.size(), 5u);

    bool saw_tool_result_1 = false;
    bool saw_tool_result_2 = false;
    for (const auto& message : model.requests()[1].messages) {
        if (message.role == agent::MessageRole::Tool && message.tool_call_id == "call_1") {
            saw_tool_result_1 = true;
            EXPECT_NE(message.content.find("Windows"), std::string::npos);
        }
        if (message.role == agent::MessageRole::Tool && message.tool_call_id == "call_2") {
            saw_tool_result_2 = true;
            EXPECT_NE(message.content.find("4096"), std::string::npos);
        }
    }
    EXPECT_TRUE(saw_tool_result_1);
    EXPECT_TRUE(saw_tool_result_2);
}
