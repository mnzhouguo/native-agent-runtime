#include "agent/agent.h"
#include "agent/model_client.h"
#include "agent/system_prompt.h"

#include <gtest/gtest.h>

#include <deque>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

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

fs::path make_temp_session_dir(const std::string& name) {
    const fs::path dir = fs::temp_directory_path() / "nar_transcript_test" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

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

    agent::Agent agent(model, registry, agent::AgentConfig{"You are a device assistant.", 4, "mock", ""});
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

// 业务：空 system_prompt + 有 session_dir → 注入替换后的默认提示，并把可编辑上下文落到 transcript.json；
// 磁盘编辑后下一 Turn 的模型输入采用编辑后的上下文。
TEST(AgentLoopTest, WritesEditableTranscriptAndReloadsEditsOnNextTurn) {
    const fs::path session_dir = make_temp_session_dir("reload");
    ScriptedModelClient model({
        agent::ModelResponse{"first-done", {}},
        agent::ModelResponse{"second-done", {}},
    });
    agent::ToolRegistry registry;
    agent::Agent agent(model,
                       registry,
                       agent::AgentConfig{"", 2, "mock", session_dir.u8string()});

    ASSERT_FALSE(agent.transcript_path().empty());
    const fs::path transcript = fs::u8path(agent.transcript_path());

    const auto turn1 = agent.run("turn-one");
    ASSERT_TRUE(turn1.is_ok()) << turn1.error();
    ASSERT_EQ(model.requests().size(), 1u);
    ASSERT_FALSE(model.requests()[0].messages.empty());
    const auto& system = model.requests()[0].messages.front();
    EXPECT_EQ(system.role, agent::MessageRole::System);
    EXPECT_EQ(system.content.find("{transcript_path}"), std::string::npos) << system.content;
    EXPECT_EQ(system.content.find("{image_part}"), std::string::npos) << system.content;
    EXPECT_NE(system.content.find(agent.transcript_path()), std::string::npos) << system.content;
    ASSERT_TRUE(fs::exists(transcript)) << agent.transcript_path();

    {
        std::ofstream out(transcript, std::ios::binary | std::ios::trunc);
        out << R"({"messages":[{"role":"user","content":"FROM_DISK"}]})";
        ASSERT_TRUE(out.good());
    }

    const auto turn2 = agent.run("turn-two");
    ASSERT_TRUE(turn2.is_ok()) << turn2.error();
    ASSERT_EQ(model.requests().size(), 2u);

    bool saw_from_disk = false;
    bool saw_turn_one = false;
    bool saw_turn_two = false;
    for (const auto& message : model.requests()[1].messages) {
        if (message.content.find("FROM_DISK") != std::string::npos) {
            saw_from_disk = true;
        }
        if (message.content.find("turn-one") != std::string::npos) {
            saw_turn_one = true;
        }
        if (message.content.find("turn-two") != std::string::npos) {
            saw_turn_two = true;
        }
    }
    EXPECT_TRUE(saw_from_disk);
    EXPECT_FALSE(saw_turn_one);
    EXPECT_TRUE(saw_turn_two);
}
