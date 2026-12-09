#include "agent/tool.h"

#include <utility>

namespace agent {

Result<void> ToolRegistry::register_tool(Tool tool) {
    if (tool.spec.name.empty()) {
        return Result<void>::err("tool name is empty");
    }
    if (!tool.handler) {
        return Result<void>::err("tool handler is empty");
    }
    if (tools_.find(tool.spec.name) != tools_.end()) {
        return Result<void>::err("tool already registered: " + tool.spec.name);
    }
    tools_.emplace(tool.spec.name, std::move(tool));
    return Result<void>::ok();
}

const Tool* ToolRegistry::find(const std::string& name) const {
    const auto it = tools_.find(name);
    return it == tools_.end() ? nullptr : &it->second;
}

bool ToolRegistry::contains(const std::string& name) const {
    return tools_.find(name) != tools_.end();
}

std::vector<ToolSpec> ToolRegistry::specs() const {
    std::vector<ToolSpec> out;
    out.reserve(tools_.size());
    for (const auto& [_, tool] : tools_) {
        out.push_back(tool.spec);
    }
    return out;
}

std::size_t ToolRegistry::size() const noexcept {
    return tools_.size();
}

}  // namespace agent
