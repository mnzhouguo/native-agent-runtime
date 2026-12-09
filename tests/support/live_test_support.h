#pragma once

#include "agent/agent.h"
#include "agent/bash_tool.h"
#include "agent/curl_http_transport.h"
#include "agent/openai_client.h"
#include "agent/process_runner.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace nar_test {
namespace fs = std::filesystem;

inline fs::path utf8_path(const std::string& utf8) {
#if defined(_WIN32)
    if (utf8.empty()) {
        return {};
    }
    const int needed =
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        throw std::runtime_error("failed to convert utf8 path");
    }
    std::wstring wide(needed, L'\0');
    MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return fs::path(wide);
#else
    return fs::path(utf8);
#endif
}

inline void load_dotenv_from(const fs::path& env_path) {
    std::ifstream in(env_path);
    if (!in) {
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const auto key = line.substr(0, eq);
        const auto value = line.substr(eq + 1);
#if defined(_WIN32)
        _putenv_s(key.c_str(), value.c_str());
#else
        setenv(key.c_str(), value.c_str(), 0);
#endif
    }
}

inline void load_project_dotenv() {
#ifdef NAR_SOURCE_DIR
    load_dotenv_from(fs::path(NAR_SOURCE_DIR) / ".env");
#endif
    load_dotenv_from(fs::current_path() / ".env");
}

inline std::string env_or(const char* name, const char* fallback) {
    const char* value = std::getenv(name);
    return (value == nullptr || value[0] == '\0') ? fallback : value;
}

inline std::string require_api_key() {
    load_project_dotenv();
    return env_or("NAR_API_KEY", "");
}

inline fs::path fixture_root() {
    load_project_dotenv();
    if (const char* env = std::getenv("NAR_MD_FIXTURE_ROOT"); env != nullptr && env[0] != '\0') {
        return utf8_path(env);
    }
    // Default local knowledge-base fixtures for Markdown acceptance tests.
    return utf8_path("D:/obsidian/02_知识库/30_技术栈/4_模型层");
}

inline fs::path make_temp_workspace(const std::string& prefix) {
    static std::atomic<unsigned> seq{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = fs::temp_directory_path() /
                      (prefix + std::to_string(stamp) + "_" + std::to_string(seq.fetch_add(1)));
    fs::create_directories(path);
    return path;
}

inline void write_text_file(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

inline std::string read_text_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

inline void copy_fixture(const std::string& relative_utf8, const fs::path& dest) {
    const auto src = fixture_root() / utf8_path(relative_utf8);
    if (!fs::exists(src)) {
        throw std::runtime_error("fixture not found: " + src.u8string());
    }
    fs::create_directories(dest.parent_path());
    fs::copy_file(src, dest, fs::copy_options::overwrite_existing);
}

inline bool bash_tool_used(const agent::Agent& agent) {
    for (const auto& message : agent.context().messages()) {
        if (message.role == agent::MessageRole::Assistant) {
            for (const auto& call : message.tool_calls) {
                if (call.name == "bash") {
                    return true;
                }
            }
        }
        if (message.role == agent::MessageRole::Tool && message.name == "bash") {
            return true;
        }
    }
    return false;
}

struct LiveBashAgent {
    agent::CurlHttpTransport transport;
    agent::OpenAiClient model;
    agent::ToolRegistry registry;
    agent::Agent agent;

    LiveBashAgent(std::string working_directory, std::size_t max_steps)
        : transport(),
          model(transport,
                env_or("NAR_BASE_URL", "https://llm.talkweb.com.cn/v1"),
                env_or("NAR_API_KEY", ""),
                env_or("NAR_MODEL", "glm-5.3-flash")),
          registry(),
          agent(model,
                registry,
                agent::AgentConfig{
                    "You are a Markdown editing agent. Complete the user task by calling the bash "
                    "tool. Read files with cat/grep before editing. Prefer precise sed/awk "
                    "replacements or rewrite via a temp file then mv. Never leave a half-written "
                    "target file. Preserve unrelated content, Chinese text, code fences, tables, "
                    "links and images. After edits, verify with cat or diff. Work only inside the "
                    "provided workspace. Reply briefly in Chinese when finished.",
                    max_steps,
                    env_or("NAR_MODEL", "glm-5.3-flash"),
                }) {
        auto tool = agent::make_bash_tool(agent::ProcessRunner{}, std::move(working_directory));
        const auto ok = registry.register_tool(std::move(tool));
        if (!ok.is_ok()) {
            throw std::runtime_error(ok.error());
        }
    }

    agent::Result<std::string> run(const std::string& prompt) {
        auto result = agent.run(prompt);
        for (int attempt = 0; attempt < 3 && !result.is_ok(); ++attempt) {
            const auto& err = result.error();
            if (err.find("502") == std::string::npos && err.find("503") == std::string::npos &&
                err.find("504") == std::string::npos && err.find("Time-out") == std::string::npos) {
                break;
            }
            result = agent.run(prompt);
        }
        return result;
    }
};

}  // namespace nar_test
