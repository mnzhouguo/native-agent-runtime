#include "agent/nar_c_api.h"

#include "agent/agent.h"
#include "agent/bash_tool.h"
#include "agent/model_service.h"
#include "agent/mcp_gateway.h"
#include "agent/curl_http_transport.h"
#include "agent/openai_client.h"
#include "agent/process_runner.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <charconv>
#include <unordered_map>
#include <utility>

struct NarAgent {
    agent::CurlHttpTransport transport;
    std::unique_ptr<agent::OpenAiClient> client;
    NarToolActivityCallback tool_activity = nullptr;
    agent::ToolRegistry tools;
    std::unique_ptr<agent::Agent> runtime;
    std::string last_reply;
    std::string last_trace;
    std::string last_error;
};

namespace {

std::string json_escape(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (unsigned char c : input) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                char buf[7];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

std::string build_trace_json(const agent::Agent& runtime, std::size_t start) {
    const auto& messages = runtime.context().messages();
    std::unordered_map<std::string, agent::ToolCall> calls_by_id;
    for (std::size_t i = start; i < messages.size(); ++i) {
        const auto& message = messages[i];
        if (message.role != agent::MessageRole::Assistant) {
            continue;
        }
        for (const auto& call : message.tool_calls) {
            calls_by_id[call.id] = call;
        }
    }

    std::string json = "[";
    bool first = true;
    for (std::size_t i = start; i < messages.size(); ++i) {
        const auto& message = messages[i];
        if (message.role != agent::MessageRole::Tool) {
            continue;
        }
        std::string name = message.name;
        std::string arguments;
        const auto it = calls_by_id.find(message.tool_call_id);
        if (it != calls_by_id.end()) {
            if (name.empty()) {
                name = it->second.name;
            }
            arguments = it->second.arguments;
        }
        if (!first) {
            json += ',';
        }
        first = false;
        json += "{\"name\":\"";
        json += json_escape(name);
        json += "\",\"arguments\":\"";
        json += json_escape(arguments);
        json += "\",\"content\":\"";
        json += json_escape(message.content);
        json += "\",\"isError\":";
        json += message.is_error ? "true}" : "false}";
    }
    json += ']';
    return json;
}

NarAgent* create_agent(const char* workspace, const char* system_prompt, const char* url,
                       const char* key, const char* model, const char* session_dir = nullptr) {
    if (!key || !*key || !url || !model) {
        return nullptr;
    }
    try {
        auto agent = std::make_unique<NarAgent>();
        agent->client = std::make_unique<agent::OpenAiClient>(agent->transport, url, key, model);
        const std::string cwd = workspace == nullptr ? std::string{} : workspace;
        auto bash = agent::make_bash_tool(agent::ProcessRunner{}, cwd);
        bash.handler = [owner = agent.get(), run = std::move(bash.handler)](const std::string& args) {
            if (owner->tool_activity) owner->tool_activity(1);
            auto result = run(args);
            if (owner->tool_activity) owner->tool_activity(0);
            return result;
        };
        const auto ok = agent->tools.register_tool(std::move(bash));
        if (!ok.is_ok()) {
            return nullptr;
        }
        agent::AgentConfig config{system_prompt ? system_prompt : "", 16, model};
        if (session_dir && *session_dir) {
            config.session_dir = session_dir;
            config.persistent_context = true;
        }
        config.editable_transcript = false;
        agent->runtime = std::make_unique<agent::Agent>(*agent->client, agent->tools,
                                                        std::move(config));
        agent->last_trace = "[]";
        return agent.release();
    } catch (...) {
        return nullptr;
    }
}

}  // namespace

extern "C" {

void nar_agent_set_tool_activity_callback(NarAgent* agent, NarToolActivityCallback callback) {
    if (agent) agent->tool_activity = callback;
}

NarAgent* nar_agent_create(const char* workspace) {
    auto& llm = agent::ModelService::instance();
    llm.configure_from_env();
    return create_agent(workspace, std::getenv("NAR_SYSTEM_PROMPT"), llm.base_url().c_str(),
                        llm.api_key().c_str(), llm.model().c_str());
}

NarAgent* nar_agent_create_with_endpoint(const char* base_url,
                                         const char* api_key,
                                         const char* model,
                                         const char* workspace) {
    if (!base_url || !api_key || !*api_key || !model) return nullptr;
    agent::ModelService::instance().configure(base_url, api_key, model);
    auto& llm = agent::ModelService::instance();
    return create_agent(workspace, std::getenv("NAR_SYSTEM_PROMPT"), llm.base_url().c_str(),
                        llm.api_key().c_str(), llm.model().c_str());
}

NarAgent* nar_agent_create_with_prompt(const char* base_url, const char* api_key,
                                       const char* model, const char* workspace,
                                       const char* system_prompt) {
    if (!base_url || !api_key || !*api_key || !model || !system_prompt || !*system_prompt) {
        return nullptr;
    }
    return create_agent(workspace, system_prompt, base_url, api_key, model);
}

NarAgent* nar_agent_open_session(const char* url, const char* key, const char* model,
                                 const char* workspace, const char* prompt, const char* dir) {
    if (!dir || !*dir || !prompt || !*prompt) return nullptr;
    return create_agent(workspace, prompt, url, key, model, dir);
}

int nar_agent_configure_mcp(NarAgent* agent, const char* gateway_url,
                            const char* workspace_id, const char* agent_id) {
    if (!agent) return 0;
    if (!gateway_url || !workspace_id || !agent_id) {
        agent->last_error = "MCP 网关配置无效";
        return 0;
    }
    try {
        const auto result = agent::register_mcp_tools(agent->tools, agent->transport,
                                                       gateway_url, workspace_id, agent_id);
        if (!result.is_ok()) {
            agent->last_error = result.error();
            return 0;
        }
        agent->last_error.clear();
        return 1;
    } catch (const std::exception& error) {
        agent->last_error = error.what();
        return 0;
    }
}

const char* nar_agent_run(NarAgent* agent, const char* user_input) {
    if (agent == nullptr) {
        return nullptr;
    }
    if (user_input == nullptr) {
        agent->last_error = "user_input is null";
        return nullptr;
    }
    try {
        agent->last_trace = "[]";
        const auto start = agent->runtime->context().messages().size();
        const auto result = agent->runtime->run(user_input);
        agent->last_trace = build_trace_json(*agent->runtime, start);
        if (!result.is_ok()) {
            agent->last_error = result.error();
            agent->last_reply.clear();
            return nullptr;
        }
        agent->last_error.clear();
        agent->last_reply = result.value();
        return agent->last_reply.c_str();
    } catch (const std::exception& ex) {
        agent->last_error = ex.what();
        agent->last_reply.clear();
        return nullptr;
    } catch (...) {
        agent->last_error = "unknown error";
        agent->last_reply.clear();
        return nullptr;
    }
}

const char* nar_agent_last_trace(NarAgent* agent) {
    return agent == nullptr ? nullptr : agent->last_trace.c_str();
}

const char* nar_agent_last_error(NarAgent* agent) {
    return agent == nullptr ? nullptr : agent->last_error.c_str();
}

const char* nar_user_error_message(const char* diagnostic) {
    const std::string_view error = diagnostic ? diagnostic : "";
    constexpr std::string_view prefix = "http status ";
    int status = 0;
    if (error.substr(0, prefix.size()) == prefix) {
        const auto end = error.data() + error.size();
        const auto parsed = std::from_chars(error.data() + prefix.size(), end, status);
        if (parsed.ec != std::errc{} || (parsed.ptr != end && *parsed.ptr != ':')) status = 0;
    }
    switch (status) {
    case 408:
    case 504: return "模型服务响应超时。请稍后在当前对话中发送“继续”。";
    case 401: return "模型服务未接受当前密钥。请在模型设置中检查 API 密钥。";
    case 402: return "模型服务的账户额度不足。请检查账户余额或可用额度。";
    case 403: return "当前账户没有权限使用这项模型服务。请检查账户授权。";
    case 404: return "未找到所选模型或服务地址。请检查模型设置。";
    case 413: return "本次请求超过了服务允许的大小。请缩小处理范围后再试。";
    case 429: return "模型服务限制了本次请求。可能是请求过于频繁或额度已用完，请稍后重试或检查额度。";
    default: break;
    }
    if (status >= 500 && status < 600) return "模型服务暂时不可用。请稍后在当前对话中发送“继续”。";
    if (error == "agent exceeded max_steps") return "已达到本轮步骤上限。可以发送“继续”，接着处理。";
    if (error == "Timeout was reached") return "连接模型服务超时。请检查网络后重试。";
    if (error == "Could not resolve hostname" || error == "Could not connect to server")
        return "无法连接到模型服务。请检查网络连接和服务地址。";
    return "这次回复未能完成。请再试一次，若持续出现，请检查模型设置或查看运行日志。";
}

void nar_agent_destroy(NarAgent* agent) {
    delete agent;
}

}  // extern "C"
