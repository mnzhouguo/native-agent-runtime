#pragma once

#include "agent/types.h"

#include <cstddef>
#include <vector>

namespace agent {

class Context {
public:
    void add(Message message);
    void add_tool_result(const ToolResult& result);

    [[nodiscard]] const std::vector<Message>& messages() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    void clear();

private:
    std::vector<Message> messages_;
};

}  // namespace agent
