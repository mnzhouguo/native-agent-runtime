#include "agent/transcript.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <sstream>

namespace agent {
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
    return "user";
}

bool role_from_string(const std::string& value, MessageRole& role) {
    if (value == "system") {
        role = MessageRole::System;
        return true;
    }
    if (value == "user") {
        role = MessageRole::User;
        return true;
    }
    if (value == "assistant") {
        role = MessageRole::Assistant;
        return true;
    }
    if (value == "tool") {
        role = MessageRole::Tool;
        return true;
    }
    return false;
}

nlohmann::json parts_to_json(const std::vector<ContentPart>& parts) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& part : parts) {
        if (part.type == "image_url") {
            arr.push_back({
                {"type", "image_url"},
                {"image_url", {{"url", part.image_url}, {"detail", "auto"}}},
            });
        } else {
            arr.push_back({{"type", "text"}, {"text", part.text}});
        }
    }
    return arr;
}

void parse_content_field(const nlohmann::json& content, Message& message) {
    message.parts.clear();
    message.content.clear();
    if (content.is_null()) {
        return;
    }
    if (content.is_string()) {
        message.content = content.get<std::string>();
        return;
    }
    if (!content.is_array()) {
        message.content = content.dump();
        return;
    }
    std::ostringstream oss;
    for (const auto& part : content) {
        if (!part.is_object()) {
            continue;
        }
        ContentPart cp;
        cp.type = part.value("type", "");
        if (cp.type == "text" || cp.type == "input_text" || cp.type == "output_text") {
            cp.type = "text";
            cp.text = part.value("text", "");
            oss << cp.text;
            message.parts.push_back(std::move(cp));
            continue;
        }
        if (cp.type == "image_url" || cp.type == "input_image" || cp.type == "image") {
            cp.type = "image_url";
            if (part.contains("image_url")) {
                const auto& image = part["image_url"];
                cp.image_url = image.is_string() ? image.get<std::string>() : image.value("url", "");
            } else if (part.contains("source") && part["source"].is_object()) {
                cp.image_url = part["source"].value("url", "");
            }
            message.parts.push_back(std::move(cp));
            continue;
        }
        if (part.contains("text") && part["text"].is_string()) {
            cp.type = "text";
            cp.text = part["text"].get<std::string>();
            oss << cp.text;
            message.parts.push_back(std::move(cp));
        }
    }
    message.content = oss.str();
}

nlohmann::json message_content_json(const Message& message) {
    if (!message.parts.empty()) {
        return parts_to_json(message.parts);
    }
    return message.content;
}

nlohmann::json message_to_json(const Message& message) {
    nlohmann::json item{{"role", role_to_string(message.role)}};
    if (message.role == MessageRole::Tool) {
        item["tool_call_id"] = message.tool_call_id;
        if (!message.name.empty()) {
            item["name"] = message.name;
        }
        item["content"] = message.content;
        if (message.is_error) item["is_error"] = true;
        return item;
    }
    if (message.role == MessageRole::Assistant && !message.tool_calls.empty()) {
        item["content"] = message.content.empty() && message.parts.empty()
                              ? nlohmann::json(nullptr)
                              : message_content_json(message);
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
    item["content"] = message_content_json(message);
    return item;
}

bool message_from_json(const nlohmann::json& item, Message& message, std::string& error) {
    if (!item.is_object() || !item.contains("role") || !item["role"].is_string()) {
        error = "message missing role";
        return false;
    }
    if (!role_from_string(item["role"].get<std::string>(), message.role)) {
        error = "unknown role";
        return false;
    }
    if (item.contains("content")) {
        parse_content_field(item["content"], message);
    } else {
        message.content.clear();
        message.parts.clear();
    }
    message.tool_call_id = item.value("tool_call_id", "");
    message.name = item.value("name", "");
    message.is_error = item.value("is_error", false);
    message.tool_calls.clear();
    if (item.contains("tool_calls") && item["tool_calls"].is_array()) {
        for (const auto& call : item["tool_calls"]) {
            ToolCall tc;
            tc.id = call.value("id", "");
            if (call.contains("function") && call["function"].is_object()) {
                tc.name = call["function"].value("name", "");
                tc.arguments = call["function"].value("arguments", "");
            } else {
                tc.name = call.value("name", "");
                tc.arguments = call.value("arguments", "");
            }
            message.tool_calls.push_back(std::move(tc));
        }
    }
    return true;
}

void replace_all(std::string& text, std::string_view from, std::string_view to) {
    if (from.empty()) {
        return;
    }
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
}

}  // namespace

std::string render_system_prompt(std::string_view templ, const std::string& transcript_path) {
    std::string out(templ);
    const std::string path = transcript_path.empty() ? std::string("(no transcript file)") : transcript_path;
    replace_all(out, "{transcript_path}", path);
    replace_all(out, "{image_part}", kChatImagePartExample);
    return out;
}

std::string serialize_transcript(const std::vector<Message>& messages) {
    nlohmann::json body{{"messages", nlohmann::json::array()}};
    for (const auto& message : messages) {
        body["messages"].push_back(message_to_json(message));
    }
    // bash 工具输出可能含非 UTF-8 字节；与 LogSink / OpenAI request 一致做 replace，避免整轮 loop 崩溃。
    return body.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
}

bool parse_transcript(const std::string& raw, std::vector<Message>& out, std::string& error) {
    const auto data = nlohmann::json::parse(raw, nullptr, false);
    if (data.is_discarded()) {
        error = "invalid json";
        return false;
    }
    const nlohmann::json* list = nullptr;
    if (data.is_array()) {
        list = &data;
    } else if (data.is_object() && data.contains("messages") && data["messages"].is_array()) {
        list = &data["messages"];
    } else if (data.is_object() && data.contains("items") && data["items"].is_array()) {
        list = &data["items"];
    } else {
        error = "expected {\"messages\": [...]}";
        return false;
    }
    std::vector<Message> messages;
    messages.reserve(list->size());
    for (const auto& item : *list) {
        Message message;
        if (!message_from_json(item, message, error)) {
            return false;
        }
        messages.push_back(std::move(message));
    }
    out = std::move(messages);
    return true;
}

std::string content_sha(const std::string& raw) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : raw) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    std::ostringstream oss;
    oss << std::hex << hash;
    return oss.str();
}

}  // namespace agent
