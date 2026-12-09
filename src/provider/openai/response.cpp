#include "agent/types.h"

#include <nlohmann/json.hpp>

#include <stdexcept>
#include <string>

namespace agent {
namespace openai {

ModelResponse parse_chat_completions_response(const std::string& body) {
    const auto json = nlohmann::json::parse(body);
    if (json.contains("error")) {
        const auto& error = json.at("error");
        if (error.is_object() && error.contains("message")) {
            throw std::runtime_error(error.at("message").get<std::string>());
        }
        throw std::runtime_error(error.dump());
    }

    const auto& message = json.at("choices").at(0).at("message");
    ModelResponse response;

    if (message.contains("content") && !message.at("content").is_null()) {
        response.content = message.at("content").get<std::string>();
    }

    if (message.contains("tool_calls") && message.at("tool_calls").is_array()) {
        for (const auto& call : message.at("tool_calls")) {
            ToolCall tool_call;
            tool_call.id = call.at("id").get<std::string>();
            tool_call.name = call.at("function").at("name").get<std::string>();
            tool_call.arguments = call.at("function").at("arguments").get<std::string>();
            response.tool_calls.push_back(std::move(tool_call));
        }
    }

    return response;
}

}  // namespace openai
}  // namespace agent
