#include "agent/compaction.h"
#include "agent/system_prompt.h"

#include <sstream>
#include <utility>

namespace agent {
namespace {

constexpr const char* kPrefix =
    "The conversation history before this point was compacted into the following summary:\n\n<summary>\n";
constexpr const char* kSuffix = "\n</summary>";

bool is_user_start(const Message& message) {
    if (message.role != MessageRole::User) {
        return false;
    }
    return message.content.find("[harness]") != 0 && message.content.find(kPrefix) != 0;
}

std::string serialize_for_summary(const std::vector<Message>& messages) {
    std::ostringstream out;
    for (const auto& message : messages) {
        const char* role = "User";
        switch (message.role) {
            case MessageRole::System:
                role = "System";
                break;
            case MessageRole::Assistant:
                role = "Assistant";
                break;
            case MessageRole::Tool:
                role = "Tool";
                break;
            case MessageRole::User:
                role = "User";
                break;
        }
        std::string body = message.content;
        if (body.size() > 2000) {
            body = body.substr(0, 2000) + "\n[... truncated]";
        }
        if (!message.tool_calls.empty()) {
            for (const auto& call : message.tool_calls) {
                out << "[Assistant tool call]: " << call.name << "(" << call.arguments << ")\n\n";
            }
        }
        if (!body.empty()) {
            out << "[" << role << "]: " << body << "\n\n";
        }
    }
    return out.str();
}

// 从尾部累加 token，在用户回合边界切开：history 待摘要，kept 保留原文。
bool prepare_cut(const std::vector<Message>& messages,
                 std::size_t keep_recent_tokens,
                 std::vector<Message>& history,
                 std::vector<Message>& kept) {
    if (messages.size() < 4) {
        return false;
    }
    std::size_t total = 0;
    std::size_t cut = messages.size();
    for (std::size_t i = messages.size(); i > 0; --i) {
        total += estimate_message_tokens(messages[i - 1]);
        cut = i - 1;
        if (total >= keep_recent_tokens) {
            break;
        }
    }
    while (cut > 0 && !is_user_start(messages[cut])) {
        --cut;
    }
    if (cut == 0 || cut >= messages.size()) {
        return false;
    }
    history.assign(messages.begin(), messages.begin() + static_cast<std::ptrdiff_t>(cut));
    kept.assign(messages.begin() + static_cast<std::ptrdiff_t>(cut), messages.end());
    return !history.empty() && !kept.empty();
}

}  // namespace

std::size_t estimate_message_tokens(const Message& message) {
    std::size_t chars = message.content.size() + message.name.size() + message.tool_call_id.size();
    for (const auto& part : message.parts) {
        if (part.type == "image_url") {
            chars += 4800;
        } else {
            chars += part.text.size() + part.image_url.size();
        }
    }
    for (const auto& call : message.tool_calls) {
        chars += call.name.size() + call.arguments.size() + call.id.size();
    }
    return (chars + 3) / 4;
}

std::size_t estimate_messages_tokens(const std::vector<Message>& messages) {
    std::size_t total = 0;
    for (const auto& message : messages) {
        total += estimate_message_tokens(message);
    }
    return total;
}

bool compact_messages(std::vector<Message>& messages,
                      ModelClient& model,
                      const CompactOptions& options) {
    if (options.threshold_tokens == 0) {
        return false;
    }
    const std::size_t before = estimate_messages_tokens(messages);
    if (before <= options.threshold_tokens) {
        return false;
    }

    std::vector<Message> history;
    std::vector<Message> kept;
    if (!prepare_cut(messages, options.keep_recent_tokens, history, kept)) {
        return false;
    }

    std::ostringstream prompt;
    prompt << "<conversation>\n" << serialize_for_summary(history) << "</conversation>\n\n" << load_prompt("summary-format.txt");

    ModelRequest request;
    {
        Message system;
        system.role = MessageRole::System;
        system.content = load_prompt("summary-system.txt");
        request.messages.push_back(std::move(system));
        Message user;
        user.role = MessageRole::User;
        user.content = prompt.str();
        request.messages.push_back(std::move(user));
    }

    auto response = model.complete(request);
    if (!response.is_ok() || response.value().content.empty() || response.value().has_tool_calls()) {
        return false;
    }

    Message summary;
    summary.role = MessageRole::User;
    summary.content = std::string(kPrefix) + response.value().content + kSuffix;

    std::vector<Message> replacement;
    replacement.reserve(1 + kept.size());
    // 保留原 system 提示（若 history 里有）。
    for (const auto& message : history) {
        if (message.role == MessageRole::System) {
            replacement.push_back(message);
        }
    }
    replacement.push_back(std::move(summary));
    for (auto& message : kept) {
        replacement.push_back(std::move(message));
    }

    if (estimate_messages_tokens(replacement) >= before) {
        return false;
    }
    messages = std::move(replacement);
    return true;
}

}  // namespace agent
