#include "agent/agent.h"
#include "agent/model_service.h"

#include "support/live_test_support.h"

#include <gtest/gtest.h>

TEST(LiveAgentTest, RealModelCanCallCppToolsAndFinish) {
    if (nar_test::require_api_key().empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    auto& llm = agent::ModelService::instance();

    agent::ToolRegistry registry;
    ASSERT_TRUE(registry
                    .register_tool(agent::Tool{
                        agent::ToolSpec{
                            "get_device_info",
                            "Return basic device information.",
                            R"({"type":"object","properties":{}})",
                        },
                        [](const std::string&) {
                            return agent::Result<std::string>::ok(
                                R"({"os":"Windows","arch":"x64","hostname":"dev-box"})");
                        },
                    })
                    .is_ok());
    ASSERT_TRUE(registry
                    .register_tool(agent::Tool{
                        agent::ToolSpec{
                            "get_memory_usage",
                            "Return current memory usage in MB.",
                            R"({"type":"object","properties":{}})",
                        },
                        [](const std::string&) {
                            return agent::Result<std::string>::ok(
                                R"({"total_mb":16384,"used_mb":4096,"free_mb":12288})");
                        },
                    })
                    .is_ok());

    agent::Agent agent(
        llm.client(),
        registry,
        agent::AgentConfig{
            "You are a concise device assistant. Use tools when needed, then answer in Chinese.",
            6,
            llm.model(),
        });

    const auto result =
        agent.run("帮我查询当前设备的信息，并告诉我设备的内存使用情况。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    EXPECT_FALSE(result.value().empty());

    bool used_device_tool = false;
    bool used_memory_tool = false;
    for (const auto& message : agent.context().messages()) {
        if (message.role == agent::MessageRole::Tool && message.name == "get_device_info") {
            used_device_tool = true;
        }
        if (message.role == agent::MessageRole::Tool && message.name == "get_memory_usage") {
            used_memory_tool = true;
        }
    }
    EXPECT_TRUE(used_device_tool);
    EXPECT_TRUE(used_memory_tool);
}
