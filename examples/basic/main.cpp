#include "agent/agent.h"
#include "agent/config.h"
#include "agent/model_service.h"

#include <iostream>
#include <string>

int main() {
    auto& llm = agent::ModelService::instance();
    llm.configure_from_env();
    if (!llm.has_api_key()) {
        std::cerr << "NAR_API_KEY is required\n";
        return 1;
    }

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
        llm.client(),
        registry,
        agent::AgentConfig{
            "You are a concise device assistant. Use tools when needed, then answer briefly.",
            6,
            llm.model(),
        });

    std::cout << "native-agent-runtime " << agent::kVersion << " model=" << llm.model() << '\n';
    std::cout << "Ask> " << prompt << '\n';

    const auto result = runtime.run(prompt);
    if (!result.is_ok()) {
        std::cerr << "Error: " << result.error() << '\n';
        return 1;
    }

    std::cout << "Assistant> " << result.value() << '\n';
    return 0;
}
