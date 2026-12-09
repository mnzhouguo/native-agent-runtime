#include "agent/types.h"

#include <nlohmann/json.hpp>

#include <stdexcept>
#include <string>

namespace agent {
namespace openai {

namespace {

std::string role_to_string(MessageRole role) {
    switch (role) {
        case MessageRole::System:
            return "system";
        case MessageRole::User:
            return "user";
        case MessageRole::Assistant:
            return "assistant";
        case MessageRole::Tool:
            return "tool";
    }
    throw std::logic_error("unknown message role");
}

nlohmann::json message_to_json(const Message& message) {
    nlohmann::json item{{"role", role_to_string(message.role)}};

    if (message.role == MessageRole::Tool) {
        item["tool_call_id"] = message.tool_call_id;
        if (!message.name.empty()) {
            item["name"] = message.name;
        }
        item["content"] = message.content;
        return item;
    }

    if (message.role == MessageRole::Assistant && !message.tool_calls.empty()) {
        item["content"] = message.content.empty() ? nlohmann::json(nullptr) : nlohmann::json(message.content);
        item["tool_calls"] = nlohmann::json::array();
        for (const auto& call : message.tool_calls) {
            item["tool_calls"].push_back({
                {"id", call.id},
                {"type", "function"},
                {"function", {{"name", call.name}, {"arguments", call.arguments}}},
            });
        }
        return item;
    }

    item["content"] = message.content;
    return item;
}

}  // namespace

std::string build_chat_completions_body(const ModelRequest& request, const std::string& default_model) {
    nlohmann::json body{
        {"model", request.model.empty() ? default_model : request.model},
        {"messages", nlohmann::json::array()},
    };

    for (const auto& message : request.messages) {
        body["messages"].push_back(message_to_json(message));
    }

    if (!request.tools.empty()) {
        body["tools"] = nlohmann::json::array();
        for (const auto& tool : request.tools) {
            nlohmann::json parameters = nlohmann::json::object();
            if (!tool.parameters_json.empty()) {
                parameters = nlohmann::json::parse(tool.parameters_json);
            }
            body["tools"].push_back({
                {"type", "function"},
                {"function",
                 {
                     {"name", tool.name},
                     {"description", tool.description},
                     {"parameters", std::move(parameters)},
                 }},
            });
        }
    }

    return body.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace openai
}  // namespace agent
