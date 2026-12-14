#pragma once

#include "agent/model_client.h"
#include "agent/types.h"

#include <cstddef>
#include <string>
#include <vector>

namespace agent {

struct CompactOptions {
    // 0 = 关闭（与 FreeHand compaction.enabled=false 对应）。
    std::size_t threshold_tokens = 0;
    std::size_t keep_recent_tokens = 20000;
};

[[nodiscard]] std::size_t estimate_message_tokens(const Message& message);
[[nodiscard]] std::size_t estimate_messages_tokens(const std::vector<Message>& messages);

// FreeHand 风格：超阈值则调用模型摘要旧历史，保留近期原文；成功返回 true。
[[nodiscard]] bool compact_messages(std::vector<Message>& messages,
                                    ModelClient& model,
                                    const CompactOptions& options);

}  // namespace agent
