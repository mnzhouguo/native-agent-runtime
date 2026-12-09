#include "agent/bash_tool.h"

#include "agent/output_handler.h"

#include <cctype>
#include <optional>
#include <string>
#include <utility>

namespace agent {
namespace {

std::optional<std::string> extract_json_string_field(const std::string& json, const std::string& key) {
    const std::string pattern = "\"" + key + "\"";
    const auto key_pos = json.find(pattern);
    if (key_pos == std::string::npos) {
        return std::nullopt;
    }
    auto pos = key_pos + pattern.size();
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != ':') {
        return std::nullopt;
    }
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != '"') {
        return std::nullopt;
    }
    ++pos;

    std::string value;
    while (pos < json.size()) {
        const char c = json[pos++];
        if (c == '\\') {
            if (pos >= json.size()) {
                break;
            }
            const char esc = json[pos++];
            switch (esc) {
                case '"':
                case '\\':
                case '/':
                    value.push_back(esc);
                    break;
                case 'n':
                    value.push_back('\n');
                    break;
                case 'r':
                    value.push_back('\r');
                    break;
                case 't':
                    value.push_back('\t');
                    break;
                default:
                    value.push_back(esc);
                    break;
            }
            continue;
        }
        if (c == '"') {
            return value;
        }
        value.push_back(c);
    }
    return std::nullopt;
}

}  // namespace

Tool make_bash_tool(ProcessRunner runner, std::string default_working_directory) {
    Tool tool;
    tool.spec.name = "bash";
    tool.spec.description =
        "Execute a Bash command in the workspace. Use for reading and editing Markdown and other "
        "files with cat/sed/awk/printf/mv/diff/grep. Prefer safe writes via temp file then mv. "
        "Arguments JSON: {\"command\":\"...\", \"working_directory\":\"optional\"}.";
    tool.spec.parameters_json =
        R"({"type":"object","properties":{"command":{"type":"string","description":"Bash command to run"},"working_directory":{"type":"string","description":"Optional working directory"}},"required":["command"]})";

    tool.handler = [runner = std::move(runner),
                    default_cwd = std::move(default_working_directory)](
                       const std::string& arguments_json) -> Result<std::string> {
        const auto command = extract_json_string_field(arguments_json, "command");
        if (!command.has_value() || command->empty()) {
            return Result<std::string>::err("missing or empty command");
        }

        std::string cwd = default_cwd;
        if (const auto override_cwd = extract_json_string_field(arguments_json, "working_directory");
            override_cwd.has_value() && !override_cwd->empty()) {
            cwd = *override_cwd;
        }

        auto outcome = runner.run(*command, cwd);
        if (!outcome.is_ok()) {
            return Result<std::string>::err(outcome.error());
        }

        const auto formatted = format_process_output(outcome.value());
        if (outcome.value().exit_code != 0) {
            return Result<std::string>::err(formatted);
        }
        return Result<std::string>::ok(formatted);
    };

    return tool;
}

}  // namespace agent
