#include "agent/agent.h"
#include "agent/curl_http_transport.h"
#include "agent/openai_client.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

namespace {

std::string require_env(const char* name) {
    const char* value = std::getenv(name);
    EXPECT_TRUE(value != nullptr && value[0] != '\0') << name << " is required";
    return value == nullptr ? std::string{} : value;
}

std::string env_or(const char* name, const char* fallback) {
    const char* value = std::getenv(name);
    return (value == nullptr || value[0] == '\0') ? fallback : value;
}

}  // namespace

TEST(LiveAgentTest, RealModelCanCallCppToolsAndFinish) {
    const std::string api_key = require_env("NAR_API_KEY");
    if (api_key.empty()) {
        return;
    }

    agent::CurlHttpTransport transport;
    agent::OpenAiClient model(
        transport,
        env_or("NAR_BASE_URL", "https://llm.talkweb.com.cn/v1"),
        api_key,
        env_or("NAR_MODEL", "glm-5.3-flash"));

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
        model,
        registry,
        agent::AgentConfig{
            "You are a concise device assistant. Use tools when needed, then answer in Chinese.",
            6,
            env_or("NAR_MODEL", "glm-5.3-flash"),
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
