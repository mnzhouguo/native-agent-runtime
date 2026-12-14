#pragma once

#include "agent/types.h"

#include <string>
#include <string_view>
#include <vector>

namespace agent {

inline constexpr std::string_view kChatImagePartExample =
    R"({"type":"image_url","image_url":{"url":"data:image/png;base64,...","detail":"auto"}})";

[[nodiscard]] std::string render_system_prompt(std::string_view templ,
                                               const std::string& transcript_path);

[[nodiscard]] std::string serialize_transcript(const std::vector<Message>& messages);
[[nodiscard]] bool parse_transcript(const std::string& raw, std::vector<Message>& out, std::string& error);
[[nodiscard]] std::string content_sha(const std::string& raw);

}  // namespace agent
