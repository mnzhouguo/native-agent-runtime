#pragma once

#include "agent/types.h"

#include <cstddef>
#include <vector>

namespace agent {

// 会话消息账本：只存有序 Message，无副作用。
class Context {
public:
    void add(Message message);
    void add_tool_result(const ToolResult& result);

    [[nodiscard]] const std::vector<Message>& messages() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;
    void clear();
    void assign(std::vector<Message> messages);

private:
    std::vector<Message> messages_;
};

}  // namespace agent
