#include "agent/log_sink.h"

#include <filesystem>
#include <fstream>
#include <utility>

namespace agent {

FileLogSink::FileLogSink(std::string path) : path_(std::move(path)) {}

void FileLogSink::on_event(const std::string& json_line) {
    std::ofstream out(std::filesystem::u8path(path_), std::ios::app | std::ios::binary);
    if (!out) {
        return;
    }
    out << json_line << '\n';
}

const std::string& FileLogSink::path() const noexcept {
    return path_;
}

}  // namespace agent
