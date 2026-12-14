#include "agent/message.h"

#include <utility>

namespace agent {

void Context::add(Message message) {
    messages_.push_back(std::move(message));
}

void Context::add_tool_result(const ToolResult& result) {
    Message message;
    message.role = MessageRole::Tool;
    message.content = result.content;
    message.tool_call_id = result.tool_call_id;
    message.name = result.name;
    message.is_error = result.is_error;
    messages_.push_back(std::move(message));
}

const std::vector<Message>& Context::messages() const noexcept {
    return messages_;
}

std::size_t Context::size() const noexcept {
    return messages_.size();
}

bool Context::empty() const noexcept {
    return messages_.empty();
}

void Context::clear() {
    messages_.clear();
}

void Context::assign(std::vector<Message> messages) {
    messages_ = std::move(messages);
}

}  // namespace agent
