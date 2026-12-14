#pragma once

#include "agent/agent.h"
#include "agent/bash_tool.h"
#include "agent/model_service.h"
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

// ProcessRunner / FileLogSink 约定路径字符串为 UTF-8（勿用 path.string() 的本地编码）。
inline std::string path_to_utf8(const fs::path& path) {
#if defined(_WIN32)
    return path.u8string();
#else
    return path.string();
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

inline std::string require_api_key() {
    load_project_dotenv();
    auto& llm = agent::ModelService::instance();
    llm.configure_from_env();
    return llm.api_key();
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

inline constexpr const char* kLiveBashMarkdownPrompt =
    "You are a Markdown editing agent. Complete the user task by calling the bash "
    "tool. Read files with cat/grep before editing. Prefer precise sed/awk "
    "replacements or rewrite via a temp file then mv. Never leave a half-written "
    "target file. Preserve unrelated content, Chinese text, code fences, tables, "
    "links and images. After edits, verify with cat or diff. Work only inside the "
    "provided workspace. Reply briefly in Chinese when finished.";

inline agent::Agent make_model_agent(agent::ToolRegistry& registry,
                                     agent::AgentConfig config) {
    load_project_dotenv();
    auto& llm = agent::ModelService::instance();
    llm.configure_from_env();
    if (config.model.empty()) {
        config.model = llm.model();
    }
    return agent::Agent(llm.client(), registry, std::move(config));
}

struct LiveBashAgent {
    agent::ToolRegistry registry;
    agent::Agent agent;

    LiveBashAgent(std::string working_directory,
                  std::size_t max_steps,
                  std::string session_dir = {},
                  std::string system_prompt = kLiveBashMarkdownPrompt,
                  std::size_t compact_threshold_tokens = 0,
                  std::size_t compact_keep_recent_tokens = 20000)
        : registry(),
          agent(make_model_agent(
              registry,
              agent::AgentConfig{
                  std::move(system_prompt),
                  max_steps,
                  {},
                  std::move(session_dir),
                  compact_threshold_tokens,
                  compact_keep_recent_tokens,
              })) {
        auto tool = agent::make_bash_tool(agent::ProcessRunner{}, std::move(working_directory));
        const auto ok = registry.register_tool(std::move(tool));
        if (!ok.is_ok()) {
            throw std::runtime_error(ok.error());
        }
    }

    static bool is_transient_llm_error(const std::string& err) {
        return err.find("500") != std::string::npos || err.find("502") != std::string::npos ||
               err.find("503") != std::string::npos || err.find("504") != std::string::npos ||
               err.find("Time-out") != std::string::npos ||
               err.find("timeout") != std::string::npos ||
               err.find("server_error") != std::string::npos ||
               err.find("internal_error") != std::string::npos ||
               err.find("服务暂时异常") != std::string::npos;
    }

    agent::Result<std::string> run(const std::string& prompt) {
        auto result = agent.run(prompt);
        for (int attempt = 0; attempt < 4 && !result.is_ok(); ++attempt) {
            if (!is_transient_llm_error(result.error())) {
                break;
            }
            result = agent.run(prompt);
        }
        return result;
    }
};

}  // namespace nar_test
