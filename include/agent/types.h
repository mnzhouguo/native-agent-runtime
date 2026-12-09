#pragma once

#include <string>
#include <vector>

namespace agent {

enum class MessageRole {
    System,
    User,
    Assistant,
    Tool,
};

struct ToolCall {
    std::string id;
    std::string name;
    std::string arguments;
};

struct ToolResult {
    std::string tool_call_id;
    std::string name;
    std::string content;
    bool is_error = false;
};

struct Message {
    MessageRole role = MessageRole::User;
    std::string content;
    std::vector<ToolCall> tool_calls;
    std::string tool_call_id;
    std::string name;
};

struct ToolSpec {
    std::string name;
    std::string description;
    std::string parameters_json;
};

struct ModelRequest {
    std::string model;
    std::vector<Message> messages;
    std::vector<ToolSpec> tools;
};

struct ModelResponse {
    std::string content;
    std::vector<ToolCall> tool_calls;

    [[nodiscard]] bool has_tool_calls() const noexcept {
        return !tool_calls.empty();
    }
};

}  // namespace agent
