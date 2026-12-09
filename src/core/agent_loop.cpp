#include "agent/agent.h"

namespace agent {
namespace {

// 将模型回复转为会话中的 Assistant 消息，并带上可能的 tool_calls。
Message make_assistant_message(const ModelResponse& response) {
    Message message;
    message.role = MessageRole::Assistant;
    message.content = response.content;
    message.tool_calls = response.tool_calls;
    return message;
}

}  // namespace

// Agent 主循环：用户输入 → 模型推理 →（可选）执行工具 → 回填结果，直到给出最终答复或步数耗尽。
Result<std::string> Agent::run(const std::string& user_input) {
    // 每次 run 从干净上下文开始，避免跨次调用污染。
    context_.clear();

    if (!config_.system_prompt.empty()) {
        context_.add(Message{MessageRole::System, config_.system_prompt});
    }
    context_.add(Message{MessageRole::User, user_input});

    // 工具执行器：持有工具注册表，负责按 tool_calls 查找并调用对应 handler。
    ToolExecutor executor(*tools_);

    // 逐步与模型交互；每步最多发起一次 complete，并可能执行一批工具。
    for (std::size_t step = 0; step < config_.max_steps; ++step) {
        ModelRequest request;
        request.model = config_.model;
        request.messages = context_.messages();
        request.tools = tools_->specs();

        auto response = model_->complete(request);
        if (!response.is_ok()) {
            return Result<std::string>::err(response.error());
        }

        // 先把本轮 Assistant 回复写入上下文，再决定是结束还是继续调工具。
        context_.add(make_assistant_message(response.value()));

        // 无工具调用：模型已给出最终文本，直接返回。
        if (!response.value().has_tool_calls()) {
            return Result<std::string>::ok(response.value().content);
        }

        // 有工具调用：执行全部 tool_calls，将结果作为 Tool 消息追加，供下一步推理使用。
        const auto results = executor.execute_all(response.value().tool_calls);
        for (const auto& result : results) {
            context_.add_tool_result(result);
        }
    }

    // 达到 max_steps 仍未结束，视为失败，避免无限循环。
    return Result<std::string>::err("agent exceeded max_steps");
}

}  // namespace agent
