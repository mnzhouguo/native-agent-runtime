#include "agent/tool.h"

#include <stdexcept>

namespace agent {

ToolExecutor::ToolExecutor(const ToolRegistry& registry) : registry_(&registry) {}

ToolResult ToolExecutor::execute(const ToolCall& call) const {
    ToolResult result;
    result.tool_call_id = call.id;
    result.name = call.name;

    const Tool* tool = registry_->find(call.name);
    if (tool == nullptr) {
        result.is_error = true;
        result.content = "tool not found: " + call.name;
        return result;
    }

    try {
        auto outcome = tool->handler(call.arguments);
        if (!outcome.is_ok()) {
            result.is_error = true;
            result.content = outcome.error();
            return result;
        }
        result.content = std::move(outcome).value();
        return result;
    } catch (const std::exception& ex) {
        result.is_error = true;
        result.content = ex.what();
        return result;
    } catch (...) {
        result.is_error = true;
        result.content = "unknown tool exception";
        return result;
    }
}

std::vector<ToolResult> ToolExecutor::execute_all(const std::vector<ToolCall>& calls) const {
    std::vector<ToolResult> results;
    results.reserve(calls.size());
    for (const auto& call : calls) {
        results.push_back(execute(call));
    }
    return results;
}

}  // namespace agent
