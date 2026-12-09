#include "agent/agent.h"
#include "agent/config.h"
#include "agent/curl_http_transport.h"
#include "agent/openai_client.h"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

std::string env_or(const char* name, const char* fallback) {
    const char* value = std::getenv(name);
    return (value == nullptr || value[0] == '\0') ? fallback : value;
}

}  // namespace

int main() {
    const std::string api_key = env_or("NAR_API_KEY", "");
    if (api_key.empty()) {
        std::cerr << "NAR_API_KEY is required\n";
        return 1;
    }

    const std::string model = env_or("NAR_MODEL", "glm-5.3-flash");
    agent::CurlHttpTransport transport;
    agent::OpenAiClient client(
        transport, env_or("NAR_BASE_URL", "https://llm.talkweb.com.cn/v1"), api_key, model);

    agent::ToolRegistry registry;
    const auto device_ok = registry.register_tool(agent::Tool{
        agent::ToolSpec{
            "get_device_info",
            "Return basic device information.",
            R"({"type":"object","properties":{}})",
        },
        [](const std::string&) {
            return agent::Result<std::string>::ok(
                R"({"os":"Windows","arch":"x64","hostname":"dev-box"})");
        },
    });
    const auto memory_ok = registry.register_tool(agent::Tool{
        agent::ToolSpec{
            "get_memory_usage",
            "Return current memory usage in MB.",
            R"({"type":"object","properties":{}})",
        },
        [](const std::string&) {
            return agent::Result<std::string>::ok(
                R"({"total_mb":16384,"used_mb":4096,"free_mb":12288})");
        },
    });
    if (!device_ok.is_ok() || !memory_ok.is_ok()) {
        std::cerr << "failed to register tools\n";
        return 1;
    }

    const std::string prompt =
        "Help me query the current device information and tell me the memory usage.";

    agent::Agent runtime(
        client,
        registry,
        agent::AgentConfig{
            "You are a concise device assistant. Use tools when needed, then answer briefly.",
            6,
            model,
        });

    std::cout << "native-agent-runtime " << agent::kVersion << " model=" << model << '\n';
    std::cout << "Ask> " << prompt << '\n';

    const auto result = runtime.run(prompt);
    if (!result.is_ok()) {
        std::cerr << "Error: " << result.error() << '\n';
        return 1;
    }

    std::cout << "Assistant> " << result.value() << '\n';
    return 0;
}
