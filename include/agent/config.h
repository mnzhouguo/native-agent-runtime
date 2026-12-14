#pragma once

#include <cstddef>
#include <string>

namespace agent {

inline constexpr const char* kVersion = "0.2.0";

struct AgentConfig {
    std::string system_prompt;
    std::size_t max_steps = 8;
    std::string model;
    // Session 文件 Sink 输出目录；默认「会话」。空字符串表示不挂载 FileEventSink。
    std::string session_dir = "会话";
    // FreeHand 风格压缩：估计 token 超阈值则调用模型摘要；0 表示关闭。
    std::size_t compact_threshold_tokens = 0;
    std::size_t compact_keep_recent_tokens = 20000;
    bool editable_transcript = true;
    bool persistent_context = false;
};

}  // namespace agent
