#include "agent/output_handler.h"

#include <string>

namespace agent {
namespace {

std::string sanitize_utf8(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size();) {
        const unsigned char c = static_cast<unsigned char>(input[i]);
        if (c <= 0x7F) {
            out.push_back(static_cast<char>(c));
            ++i;
            continue;
        }

        int need = 0;
        if ((c & 0xE0) == 0xC0) {
            need = 1;
        } else if ((c & 0xF0) == 0xE0) {
            need = 2;
        } else if ((c & 0xF8) == 0xF0) {
            need = 3;
        } else {
            out += '?';
            ++i;
            continue;
        }

        if (i + static_cast<std::size_t>(need) >= input.size()) {
            out += '?';
            break;
        }

        bool ok = true;
        for (int j = 1; j <= need; ++j) {
            const unsigned char cont = static_cast<unsigned char>(input[i + static_cast<std::size_t>(j)]);
            if ((cont & 0xC0) != 0x80) {
                ok = false;
                break;
            }
        }
        if (!ok) {
            out += '?';
            ++i;
            continue;
        }
        out.append(input, i, static_cast<std::size_t>(need) + 1);
        i += static_cast<std::size_t>(need) + 1;
    }
    return out;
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
