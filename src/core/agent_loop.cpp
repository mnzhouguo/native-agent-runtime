#include "agent/agent.h"
#include "agent/system_prompt.h"
#include "agent/transcript.h"

#include <string_view>

namespace agent {
namespace {

Message make_assistant_message(const ModelResponse& response) {
    Message message;
    message.role = MessageRole::Assistant;
    message.content = response.content;
    message.tool_calls = response.tool_calls;
    return message;
}

std::string resolve_system_prompt(const AgentConfig& config, const std::string& transcript_path) {
    const std::string_view templ =
        config.system_prompt.empty() ? default_system_prompt() : std::string_view(config.system_prompt);
    return render_system_prompt(templ, transcript_path);
}

}  // namespace

Result<std::string> Agent::run(const std::string& user_input) {
    Turn turn(session_, user_input);

    session_.load_transcript_if_edited();
    if (session_.context().empty()) {
        session_.add(Message{MessageRole::System,
                             resolve_system_prompt(config_, session_.transcript_path())});
    }
    session_.add(Message{MessageRole::User, user_input});
    session_.save_transcript();

    ToolExecutor executor(*tools_);

    for (std::size_t step = 0; step < config_.max_steps; ++step) {
        turn.set_step(step);
        session_.prepare_model_input(*model_);

        ModelRequest request;
        request.model = config_.model;
        request.messages = session_.messages();
        request.tools = tools_->specs();

        auto response = model_->complete(request);
        if (!response.is_ok()) {
            const std::string& err = response.error();
            const bool image_capability_error =
                err.find("图片") != std::string::npos || err.find("image") != std::string::npos ||
                err.find("vision") != std::string::npos || err.find("multimodal") != std::string::npos;
            // 图片能力不足不是 transcript 结构错误，不应回滚 last_good。
            if (!image_capability_error && session_.try_revert_edited_transcript()) {
                continue;
            }
            return turn.fail_model(err);
        }

        session_.mark_transcript_accepted();
        session_.add(make_assistant_message(response.value()));
        if (!response.value().has_tool_calls()) {
            session_.finish_turn_ok();
            return turn.ok(response.value().content);
        }

        for (const auto& result : executor.execute_all(response.value().tool_calls)) {
            session_.add_tool_result(result);
        }
        session_.after_tools();
    }

    return turn.fail("agent exceeded max_steps");
}

}  // namespace agent
