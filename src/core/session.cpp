#include "agent/session.h"
#include "agent/compaction.h"
#include "agent/transcript.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>
#include <vector>

namespace agent {
namespace {

namespace fs = std::filesystem;

std::string role_name(MessageRole role) {
    switch (role) {
        case MessageRole::System:
            return "system";
        case MessageRole::User:
            return "user";
        case MessageRole::Assistant:
            return "assistant";
        case MessageRole::Tool:
            return "tool";
    }
    return "unknown";
}

std::string make_session_id() {
    const auto now = std::chrono::system_clock::now();
    const auto t = std::chrono::system_clock::to_time_t(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) %
                    1000;
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y%m%d_%H%M%S") << '_' << std::setw(3) << std::setfill('0')
        << ms.count();
    return oss.str();
}

nlohmann::json tool_calls_json(const std::vector<ToolCall>& calls) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& call : calls) {
        arr.push_back({{"id", call.id}, {"name", call.name}, {"arguments", call.arguments}});
    }
    return arr;
}

std::unique_ptr<FileLogSink> open_file_log(const std::string& session_dir,
                                           const std::string& session_id) {
    std::error_code ec;
    const fs::path dir = fs::u8path(session_dir);
    fs::create_directories(dir, ec);
    if (ec) {
        return nullptr;
    }
    const fs::path file = dir / (session_id + ".jsonl");
    return std::make_unique<FileLogSink>(file.u8string());
}

}  // namespace

Session::Session(const AgentConfig& config)
    : session_id_(make_session_id()),
      model_(config.model),
      max_steps_(config.max_steps),
      compact_{config.compact_threshold_tokens, config.compact_keep_recent_tokens} {
    if (config.session_dir.empty()) {
        return;
    }
    std::error_code ec;
    const fs::path dir = fs::u8path(config.session_dir);
    fs::create_directories(dir, ec);
    if (config.persistent_context) {
        if (ec) throw fs::filesystem_error("create session", dir, ec);
        const auto path = dir / "context.json";
        context_path_ = path.u8string();
        if (fs::exists(path)) {
            std::ifstream in(path, std::ios::binary);
            std::vector<Message> messages;
            std::string error;
            if (!in || !parse_transcript({std::istreambuf_iterator<char>(in), {}}, messages, error)
                || messages.empty() || messages.front().role != MessageRole::System) {
                throw std::runtime_error("invalid session context: " + error);
            }
            messages.front() = Message{MessageRole::System, render_system_prompt(config.system_prompt, "")};
            context_.assign(std::move(messages));
        }
    } else if (!ec && config.editable_transcript) {
        transcript_path_ = (dir / "transcript.json").u8string();
        last_good_path_ = (dir / "transcript.last_good.json").u8string();
    }
    if (auto file = open_file_log(config.session_dir, session_id_)) {
        log_path_ = file->path();
        log_ = std::move(file);
    }
}

Context& Session::context() noexcept {
    return context_;
}

const Context& Session::context() const noexcept {
    return context_;
}

const std::string& Session::log_path() const noexcept {
    return log_path_;
}

const std::string& Session::transcript_path() const noexcept {
    return transcript_path_;
}

const std::vector<Message>& Session::messages() const noexcept {
    return context_.messages();
}

void Session::save_transcript(bool mark_accepted) {
    if (!context_path_.empty()) {
        const auto path = fs::u8path(context_path_);
        const auto temp = fs::u8path(context_path_ + ".tmp");
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << serialize_transcript(context_.messages());
        out.close();
        fs::rename(temp, path);
        return;
    }
    if (transcript_path_.empty()) {
        return;
    }
    const std::string raw = serialize_transcript(context_.messages());
    {
        std::ofstream out(fs::u8path(transcript_path_), std::ios::binary | std::ios::trunc);
        if (!out) {
            return;
        }
        out << raw;
    }
    transcript_sha_ = content_sha(raw);
    saved_len_ = context_.size();
    if (mark_accepted) {
        edited_pending_ = false;
    }
    if (!edited_pending_ && !last_good_path_.empty()) {
        std::error_code ec;
        fs::copy_file(fs::u8path(transcript_path_),
                      fs::u8path(last_good_path_),
                      fs::copy_options::overwrite_existing,
                      ec);
    }
}

void Session::load_transcript_if_edited() {
    if (transcript_path_.empty()) {
        return;
    }
    const fs::path path = fs::u8path(transcript_path_);
    if (!fs::exists(path)) {
        return;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return;
    }
    const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (content_sha(raw) == transcript_sha_) {
        return;
    }
    std::vector<Message> edited;
    std::string error;
    if (!parse_transcript(raw, edited, error)) {
        emit("transcript_edit_error", nlohmann::json{{"error", error}}.dump());
        transcript_sha_ = content_sha(raw);
        return;
    }
    std::vector<Message> merged = std::move(edited);
    const auto& current = context_.messages();
    if (saved_len_ < current.size()) {
        merged.insert(merged.end(), current.begin() + static_cast<std::ptrdiff_t>(saved_len_), current.end());
    }
    const std::size_t before = saved_len_;
    context_.assign(std::move(merged));
    transcript_sha_ = content_sha(raw);
    edited_pending_ = true;
    emit("transcript_edit",
         nlohmann::json{{"items_before", before}, {"items_after", context_.size()}}.dump());
}

void Session::mark_transcript_accepted() {
    edited_pending_ = false;
}

void Session::compact_if_needed(ModelClient& model) {
    auto messages = context_.messages();
    const std::size_t before = estimate_messages_tokens(messages);
    if (!compact_messages(messages, model, compact_)) {
        return;
    }
    context_.assign(std::move(messages));
    emit("context_compact",
         nlohmann::json{{"tokens_before", before},
                        {"tokens_after", estimate_messages_tokens(context_.messages())},
                        {"size", context_.size()}}
             .dump());
    save_transcript();
}

void Session::prepare_model_input(ModelClient& model) {
    load_transcript_if_edited();
    compact_if_needed(model);
}

void Session::after_tools() {
    load_transcript_if_edited();
    save_transcript();
}

void Session::append_status_line() {
    std::ostringstream line;
    line << "[harness] turn " << turn_index_ << " | step " << step_ << " | context " << context_.size()
         << " messages | tokens n/a | cost n/a";
    Message note;
    note.role = MessageRole::User;
    note.content = line.str();
    context_.add(std::move(note));
}

void Session::finish_turn_ok() {
    append_status_line();
    save_transcript(true);
}

bool Session::try_revert_edited_transcript() {
    if (!edited_pending_ || last_good_path_.empty()) {
        return false;
    }
    const fs::path good = fs::u8path(last_good_path_);
    if (!fs::exists(good)) {
        return false;
    }
    std::ifstream in(good, std::ios::binary);
    if (!in) {
        return false;
    }
    const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<Message> messages;
    std::string error;
    if (!parse_transcript(raw, messages, error)) {
        return false;
    }
    context_.assign(std::move(messages));
    {
        std::ofstream out(fs::u8path(transcript_path_), std::ios::binary | std::ios::trunc);
        out << raw;
    }
    transcript_sha_ = content_sha(raw);
    saved_len_ = context_.size();
    edited_pending_ = false;
    Message note;
    note.role = MessageRole::User;
    note.content =
        "[harness] the API rejected your edited transcript; the last accepted transcript was restored.";
    context_.add(std::move(note));
    emit("transcript_revert", nlohmann::json{{"error", error}}.dump());
    save_transcript();
    return true;
}

void Session::emit(const std::string& type, const std::string& fields_json) {
    if (log_ == nullptr) {
        return;
    }
    ++seq_;
    nlohmann::json line = nlohmann::json::parse(fields_json, nullptr, false);
    if (line.is_discarded() || !line.is_object()) {
        line = nlohmann::json::object();
    }
    line["v"] = 1;
    line["session_id"] = session_id_;
    line["seq"] = seq_;
    line["type"] = type;
    line["turn"] = turn_index_;
    line["step"] = step_;
    log_->on_event(line.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

void Session::emit_message(const Message& message) {
    if (message.role == MessageRole::Assistant) {
        if (!message.tool_calls.empty()) {
            emit("model_tool_request",
                 nlohmann::json{{"role", role_name(message.role)},
                                {"content", message.content},
                                {"tool_calls", tool_calls_json(message.tool_calls)}}
                     .dump());
            return;
        }
        emit("model_final",
             nlohmann::json{{"role", role_name(message.role)}, {"content", message.content}}.dump());
        return;
    }
    emit("message",
         nlohmann::json{{"role", role_name(message.role)}, {"content", message.content}}.dump());
}

void Session::emit_tool_result(const ToolResult& result) {
    emit("tool_result",
         nlohmann::json{{"role", "tool"},
                        {"name", result.name},
                        {"tool_call_id", result.tool_call_id},
                        {"content", result.content},
                        {"is_error", result.is_error}}
             .dump());
}

void Session::add(Message message) {
    context_.add(message);
    emit_message(context_.messages().back());
}

void Session::add_tool_result(const ToolResult& result) {
    context_.add_tool_result(result);
    emit_tool_result(result);
}

void Session::set_step(std::size_t step) noexcept {
    step_ = step;
}

void Session::begin_turn(const std::string& user_input) {
    ++turn_index_;
    step_ = 0;
    emit("run_start",
         nlohmann::json{{"user_input", user_input}, {"model", model_}, {"max_steps", max_steps_}}
             .dump());
}

std::size_t Session::turn_index() const noexcept {
    return turn_index_;
}

Result<std::string> Session::end_ok(std::string final_text) {
    emit("run_end", nlohmann::json{{"status", "ok"}, {"final", final_text}}.dump());
    return Result<std::string>::ok(std::move(final_text));
}

Result<std::string> Session::end_err(std::string error) {
    emit("run_end", nlohmann::json{{"status", "error"}, {"error", error}}.dump());
    return Result<std::string>::err(std::move(error));
}

Result<std::string> Session::fail_model(std::string error) {
    emit("model_error", nlohmann::json{{"error", error}}.dump());
    return end_err(std::move(error));
}

Turn::Turn(Session& session, const std::string& user_input) : session_(&session) {
    session_->begin_turn(user_input);
}

void Turn::set_step(std::size_t step) noexcept {
    session_->set_step(step);
}

Result<std::string> Turn::ok(std::string final_text) {
    return session_->end_ok(std::move(final_text));
}

Result<std::string> Turn::fail(std::string error) {
    return session_->end_err(std::move(error));
}

Result<std::string> Turn::fail_model(std::string error) {
    return session_->fail_model(std::move(error));
}

}  // namespace agent
