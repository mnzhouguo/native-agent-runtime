#include "agent/output_handler.h"

#include <string>
#include <string_view>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <climits>
#else
#include <nlohmann/json.hpp>
#endif

namespace agent {
namespace {

#ifdef _WIN32
void append_line(std::string& out, std::string_view line) {
    if (line.empty()) return;
    if (line.size() > INT_MAX) throw std::length_error("tool output line too long");
    const int size = static_cast<int>(line.size());
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line.data(), size, nullptr, 0)) {
        out.append(line);
        return;
    }
    // Native Windows programs may use the ANSI code page when stdout is a pipe.
    UINT page = GetACP();
    DWORD flags = MB_ERR_INVALID_CHARS;
    int count = MultiByteToWideChar(page, flags, line.data(), size, nullptr, 0);
    if (!count) {
        page = CP_UTF8;
        flags = 0;  // Replace undecodable bytes with U+FFFD.
        count = MultiByteToWideChar(page, flags, line.data(), size, nullptr, 0);
    }
    std::wstring wide(count, L'\0');
    MultiByteToWideChar(page, flags, line.data(), size, wide.data(), count);
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, nullptr, 0, nullptr, nullptr);
    const auto offset = out.size();
    out.resize(offset + bytes);
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, out.data() + offset, bytes, nullptr, nullptr);
}
#endif

std::string sanitize_utf8(const std::string& input) {
#ifdef _WIN32
    std::string out;
    out.reserve(input.size());
    std::string_view remaining(input);
    while (!remaining.empty()) {
        const auto newline = remaining.find('\n');
        const auto length = newline == remaining.npos ? remaining.size() : newline + 1;
        append_line(out, remaining.substr(0, length));
        remaining.remove_prefix(length);
    }
    return out;
#else
    using json = nlohmann::json;
    return json::parse(json(input).dump(-1, ' ', false, json::error_handler_t::replace)).get<std::string>();
#endif
}

}  // namespace

std::string format_process_output(const ProcessOutput& output) {
    std::string text;
    text.reserve(output.stdout_text.size() + output.stderr_text.size() + 64);
    text += "exit_code: ";
    text += std::to_string(output.exit_code);
    text += "\n--- stdout ---\n";
    text += sanitize_utf8(output.stdout_text);
    if (!output.stderr_text.empty()) {
        text += "\n--- stderr ---\n";
        text += sanitize_utf8(output.stderr_text);
    }
    return text;
}

}  // namespace agent
