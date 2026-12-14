#include "agent/agent.h"
#include "agent/model_client.h"

#include <gtest/gtest.h>

#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {

class ScriptedModelClient final : public agent::ModelClient {
public:
    explicit ScriptedModelClient(std::deque<agent::ModelResponse> responses)
        : responses_(std::move(responses)) {}

    agent::Result<agent::ModelResponse> complete(const agent::ModelRequest&) override {
        if (responses_.empty()) {
            return agent::Result<agent::ModelResponse>::err("no scripted response left");
        }
        auto response = std::move(responses_.front());
        responses_.pop_front();
        return agent::Result<agent::ModelResponse>::ok(std::move(response));
    }

private:
    std::deque<agent::ModelResponse> responses_;
};

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

fs::path unique_session_dir() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return fs::temp_directory_path() / ("nar_session_" + std::to_string(stamp));
}

}  // namespace

TEST(SessionEventTest, ReopensToolContextOnlyForItsConversation) {
    const auto root = unique_session_dir();
    agent::AgentConfig config;
    config.session_dir = (root / "A").u8string();
    config.system_prompt = "first prompt";
    config.persistent_context = true;
    {
        agent::Session first(config);
        first.add({agent::MessageRole::System, config.system_prompt});
        first.add({agent::MessageRole::User, "read file"});
        agent::Message call{agent::MessageRole::Assistant, ""};
        call.tool_calls.push_back({"id-1", "bash", "{}"});
        first.add(call);
        first.add_tool_result({"id-1", "bash", fs::temp_directory_path().u8string(), false});
        first.after_tools();
    }
    config.system_prompt = "updated prompt";
    {
        agent::Session restored(config);
        ASSERT_EQ(restored.messages().size(), 4u);
        EXPECT_EQ(restored.messages().front().content, config.system_prompt);
        EXPECT_EQ(restored.messages().back().tool_call_id, "id-1");
        EXPECT_EQ(restored.messages().back().content, fs::temp_directory_path().u8string());
        config.session_dir = (root / "B").u8string();
        EXPECT_TRUE(agent::Session(config).messages().empty());
    }
    fs::remove_all(root);
}

// 业务验收：Session 事件经 FileEventSink 落盘，严格区分工具请求与工具返回。
TEST(SessionEventTest, RecordsLoopEventsDistinguishingToolCallAndResult) {
    ScriptedModelClient model({
        agent::ModelResponse{
            "",
            {agent::ToolCall{"call_1", "get_device_info", "{}"}},
        },
        agent::ModelResponse{"Device is Windows.", {}},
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

    const fs::path dir = unique_session_dir();
    fs::create_directories(dir);

    agent::Agent agent(
        model,
        registry,
        agent::AgentConfig{"You are a device assistant.", 4, "mock", dir.string()});

    const auto result = agent.run("查询设备信息");
    ASSERT_TRUE(result.is_ok()) << result.error();

    const auto path = agent.last_session_path();
    ASSERT_FALSE(path.empty());
    ASSERT_TRUE(fs::exists(path)) << path;

    const std::string body = read_file(fs::path(path));
    EXPECT_NE(body.find("\"type\":\"run_start\""), std::string::npos);
    EXPECT_NE(body.find("\"turn\":1"), std::string::npos);
    EXPECT_NE(body.find("\"type\":\"model_tool_request\""), std::string::npos);
    EXPECT_NE(body.find("\"type\":\"tool_result\""), std::string::npos);
    EXPECT_NE(body.find("get_device_info"), std::string::npos);
    EXPECT_NE(body.find("Windows"), std::string::npos);
    EXPECT_NE(body.find("\"type\":\"model_final\""), std::string::npos);
    EXPECT_NE(body.find("\"type\":\"run_end\""), std::string::npos);

    fs::remove_all(dir);
}
