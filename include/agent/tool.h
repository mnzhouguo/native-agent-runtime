#pragma once

#include "agent/result.h"
#include "agent/types.h"

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace agent {

struct Tool {
    ToolSpec spec;
    std::function<Result<std::string>(const std::string& arguments_json)> handler;
};

class ToolRegistry {
public:
    [[nodiscard]] Result<void> register_tool(Tool tool);
    [[nodiscard]] const Tool* find(const std::string& name) const;
    [[nodiscard]] bool contains(const std::string& name) const;
    [[nodiscard]] std::vector<ToolSpec> specs() const;
    [[nodiscard]] std::size_t size() const noexcept;

private:
    std::unordered_map<std::string, Tool> tools_;
};

class ToolExecutor {
public:
    explicit ToolExecutor(const ToolRegistry& registry);

    [[nodiscard]] ToolResult execute(const ToolCall& call) const;
    [[nodiscard]] std::vector<ToolResult> execute_all(const std::vector<ToolCall>& calls) const;

private:
    const ToolRegistry* registry_;
};

}  // namespace agent
