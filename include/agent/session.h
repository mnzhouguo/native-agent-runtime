#pragma once

#include "agent/compaction.h"
#include "agent/config.h"
#include "agent/log_sink.h"
#include "agent/message.h"
#include "agent/model_client.h"
#include "agent/result.h"
#include "agent/types.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace agent {

// 会话聚合根：Context + 可选 transcript/LogSink；压缩与回滚细节封装在此，供 loop 编排。
class Session {
public:
    explicit Session(const AgentConfig& config);

    [[nodiscard]] Context& context() noexcept;
    [[nodiscard]] const Context& context() const noexcept;
    [[nodiscard]] const std::string& log_path() const noexcept;
    [[nodiscard]] const std::string& transcript_path() const noexcept;
    [[nodiscard]] const std::vector<Message>& messages() const noexcept;

    void add(Message message);
    void add_tool_result(const ToolResult& result);
    void set_step(std::size_t step) noexcept;

    void begin_turn(const std::string& user_input);
    [[nodiscard]] Result<std::string> end_ok(std::string final_text);
    [[nodiscard]] Result<std::string> end_err(std::string error);
    [[nodiscard]] Result<std::string> fail_model(std::string error);

    [[nodiscard]] std::size_t turn_index() const noexcept;

    void save_transcript(bool mark_accepted = false);
    void load_transcript_if_edited();
    void mark_transcript_accepted();

    // 调用模型前：回载磁盘编辑 + 按需摘要压缩。
    void prepare_model_input(ModelClient& model);
    // 工具执行后：回载编辑并落盘。
    void after_tools();
    // 本轮结束：追加 status 行并落盘。
    void finish_turn_ok();
    // 模型失败且存在未确认编辑时，尝试恢复 last_good；成功返回 true（调用方可重试）。
    [[nodiscard]] bool try_revert_edited_transcript();

private:
    void emit(const std::string& type, const std::string& fields_json);
    void emit_message(const Message& message);
    void emit_tool_result(const ToolResult& result);
    void compact_if_needed(ModelClient& model);
    void append_status_line();

    Context context_;
    std::unique_ptr<LogSink> log_;
    std::string log_path_;
    std::string context_path_;
    std::string transcript_path_;
    std::string last_good_path_;
    std::string transcript_sha_;
    std::size_t saved_len_ = 0;
    bool edited_pending_ = false;
    std::string session_id_;
    std::string model_;
    std::size_t max_steps_ = 0;
    CompactOptions compact_;
    std::uint64_t seq_ = 0;
    std::size_t turn_index_ = 0;
    std::size_t step_ = 0;
};

class Turn {
public:
    Turn(Session& session, const std::string& user_input);

    void set_step(std::size_t step) noexcept;
    [[nodiscard]] Result<std::string> ok(std::string final_text);
    [[nodiscard]] Result<std::string> fail(std::string error);
    [[nodiscard]] Result<std::string> fail_model(std::string error);

private:
    Session* session_;
};

}  // namespace agent
