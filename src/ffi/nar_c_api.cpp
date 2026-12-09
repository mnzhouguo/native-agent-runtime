#include "agent/nar_c_api.h"

#include "agent/agent.h"
#include "agent/curl_http_transport.h"
#include "agent/openai_client.h"

#include <exception>
#include <memory>
#include <string>
#include <utility>

namespace {

struct NarAgentImpl {
    agent::CurlHttpTransport transport;
    std::unique_ptr<agent::OpenAiClient> client;
    agent::ToolRegistry tools;
    std::unique_ptr<agent::Agent> runtime;
    std::string last_reply;
    std::string last_error;
};

void register_default_tools(agent::ToolRegistry& tools) {
    (void)tools.register_tool(agent::Tool{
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
    (void)tools.register_tool(agent::Tool{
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
}

}  // namespace

struct NarAgent : NarAgentImpl {};

extern "C" {

NarAgent* nar_agent_create(const char* base_url, const char* api_key, const char* model) {
    if (base_url == nullptr || api_key == nullptr || model == nullptr || api_key[0] == '\0') {
        return nullptr;
    }

    try {
        auto agent = std::make_unique<NarAgent>();
        agent->client = std::make_unique<agent::OpenAiClient>(
            agent->transport, base_url, api_key, model);
        register_default_tools(agent->tools);
        agent->runtime = std::make_unique<agent::Agent>(
            *agent->client,
            agent->tools,
            agent::AgentConfig{
                "You are a concise assistant. Use tools when needed, then answer clearly.",
                8,
                model,
            });
        return agent.release();
    } catch (...) {
        return nullptr;
    }
}

const char* nar_agent_run(NarAgent* agent, const char* user_input) {
    if (agent == nullptr) {
        return nullptr;
    }
    agent->last_error.clear();
    agent->last_reply.clear();
    if (user_input == nullptr || user_input[0] == '\0') {
        agent->last_error = "user_input is empty";
        return nullptr;
    }

    try {
        auto result = agent->runtime->run(user_input);
        if (!result.is_ok()) {
            agent->last_error = result.error();
            return nullptr;
        }
        agent->last_reply = std::move(result).value();
        return agent->last_reply.c_str();
    } catch (const std::exception& ex) {
        agent->last_error = ex.what();
        return nullptr;
    } catch (...) {
        agent->last_error = "unknown error";
        return nullptr;
    }
}

const char* nar_agent_last_error(NarAgent* agent) {
    if (agent == nullptr) {
        return "";
    }
    return agent->last_error.c_str();
}

void nar_agent_destroy(NarAgent* agent) {
    delete agent;
}

}  // extern "C"