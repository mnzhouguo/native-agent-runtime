#include "agent/system_prompt.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace agent {
namespace {
std::filesystem::path prompt_directory() {
    if (const char* path = std::getenv("NAR_PROMPT_DIR"); path && *path) {
        return std::filesystem::u8path(path);
    }
    static const char anchor = 0;
#ifdef _WIN32
    HMODULE module = nullptr;
    std::wstring path(32768, L'\0');
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(&anchor), &module)) {
        const auto length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (length && length < path.size()) {
            path.resize(length);
            return std::filesystem::path(path).parent_path() / "prompts";
        }
    }
#else
    Dl_info info{};
    if (dladdr(&anchor, &info) && info.dli_fname) {
        return std::filesystem::absolute(info.dli_fname).parent_path() / "prompts";
    }
#endif
    throw std::runtime_error("Cannot locate NAR prompt directory");
}
}  // namespace

std::string load_prompt(const char* filename) {
    const auto path = prompt_directory() / filename;
    std::ifstream stream(path, std::ios::binary);
    std::string prompt{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
    if (stream.bad() || prompt.empty()) {
        throw std::runtime_error("Cannot read NAR prompt: " + path.u8string());
    }
    return prompt;
}

std::string_view default_system_prompt() {
    static const std::string prompt = load_prompt("default.txt");
    return prompt;
}
}  // namespace agent
