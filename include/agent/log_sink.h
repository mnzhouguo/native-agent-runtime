#pragma once

#include <string>

namespace agent {

// 日志出站端口：消费 Session 发出的事件行。
class LogSink {
public:
    virtual ~LogSink() = default;
    virtual void on_event(const std::string& json_line) = 0;
};

// 文件实现：追加写入 jsonl。
class FileLogSink final : public LogSink {
public:
    explicit FileLogSink(std::string path);
    void on_event(const std::string& json_line) override;
    [[nodiscard]] const std::string& path() const noexcept;

private:
    std::string path_;
};

}  // namespace agent
