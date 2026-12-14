#include "agent/process_runner.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace agent {
namespace {

namespace fs = std::filesystem;

bool is_wsl_stub(const fs::path& path) {
    const auto text = path.string();
    return text.find("System32") != std::string::npos ||
           text.find("system32") != std::string::npos ||
           text.find("WindowsApps") != std::string::npos;
}

bool looks_like_bash(const fs::path& path) {
    std::error_code ec;
    return !path.empty() && fs::exists(path, ec) && !ec && !is_wsl_stub(path);
}

fs::path make_temp_path(const std::string& prefix, const std::string& ext) {
    static std::atomic<unsigned> seq{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return fs::temp_directory_path() /
           (prefix + std::to_string(stamp) + "_" + std::to_string(seq.fetch_add(1)) + ext);
}

fs::path make_temp_script(const std::string& command) {
    const auto path = make_temp_path("nar_bash_", ".sh");
    std::ofstream out(path, std::ios::binary);
    out.write(command.data(), static_cast<std::streamsize>(command.size()));
    if (!command.empty() && command.back() != '\n') {
        out.put('\n');
    }
    out.close();
    return path;
}

#if defined(_WIN32)

std::wstring to_wide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int needed =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), needed);
    return wide;
}

std::string from_wide(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(needed, '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string quote_windows_arg(const std::string& arg) {
    std::string out = "\"";
    for (char c : arg) {
        if (c == '"') {
            out += '\\';
        }
        out += c;
    }
    out += '"';
    return out;
}

Result<ProcessOutput> run_windows(const std::string& bash_path,
                                  const std::string& command,
                                  const std::string& working_directory,
                                  int timeout_seconds) {
    const fs::path script = make_temp_script(command);
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdout_read = nullptr;
    HANDLE stdout_write = nullptr;
    HANDLE stderr_read = nullptr;
    HANDLE stderr_write = nullptr;
    HANDLE stdin_read = nullptr;
    HANDLE stdin_write = nullptr;
    if (!CreatePipe(&stdout_read, &stdout_write, &sa, 0) ||
        !CreatePipe(&stderr_read, &stderr_write, &sa, 0) ||
        !CreatePipe(&stdin_read, &stdin_write, &sa, 0)) {
        fs::remove(script);
        return Result<ProcessOutput>::err("failed to create output pipes");
    }
    SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stderr_read, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdin_write, HANDLE_FLAG_INHERIT, 0);

    std::string cmdline = quote_windows_arg(bash_path) + " " + quote_windows_arg(script.string());
    std::wstring wcmdline = to_wide(cmdline);
    std::wstring wcwd = working_directory.empty() ? std::wstring{} : to_wide(working_directory);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = stdin_read;
    si.hStdOutput = stdout_write;
    si.hStdError = stderr_write;

    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(
        nullptr,
        wcmdline.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        wcwd.empty() ? nullptr : wcwd.c_str(),
        &si,
        &pi);

    CloseHandle(stdout_write);
    CloseHandle(stderr_write);
    CloseHandle(stdin_read);
    CloseHandle(stdin_write);

    if (!ok) {
        CloseHandle(stdout_read);
        CloseHandle(stderr_read);
        fs::remove(script);
        return Result<ProcessOutput>::err("CreateProcessW failed for bash");
    }

    ProcessOutput output;
    char buffer[4096];
    DWORD read_n = 0;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(timeout_seconds > 0 ? timeout_seconds : 60);
    for (;;) {
        const DWORD wait = WaitForSingleObject(pi.hProcess, 10);
        auto drain = [&](HANDLE pipe, std::string& dest) {
            DWORD available = 0;
            while (PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
                if (!ReadFile(pipe, buffer, sizeof(buffer), &read_n, nullptr) || read_n == 0) {
                    break;
                }
                dest.append(buffer, read_n);
            }
        };
        drain(stdout_read, output.stdout_text);
        drain(stderr_read, output.stderr_text);
        if (wait == WAIT_OBJECT_0) {
            drain(stdout_read, output.stdout_text);
            drain(stderr_read, output.stderr_text);
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            TerminateProcess(pi.hProcess, 124);
            WaitForSingleObject(pi.hProcess, 2000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            CloseHandle(stdout_read);
            CloseHandle(stderr_read);
            fs::remove(script);
            return Result<ProcessOutput>::err("bash command timed out");
        }
    }

    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    output.exit_code = static_cast<int>(code);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(stdout_read);
    CloseHandle(stderr_read);
    fs::remove(script);
    return Result<ProcessOutput>::ok(std::move(output));
}

#else

Result<ProcessOutput> run_posix(const std::string& bash_path,
                                const std::string& command,
                                const std::string& working_directory,
                                int timeout_seconds) {
    const fs::path script = make_temp_script(command);
    int out_pipe[2] = {-1, -1};
    int err_pipe[2] = {-1, -1};
    if (pipe(out_pipe) != 0 || pipe(err_pipe) != 0) {
        fs::remove(script);
        return Result<ProcessOutput>::err("failed to create pipes");
    }

    const pid_t pid = fork();
    if (pid < 0) {
        fs::remove(script);
        return Result<ProcessOutput>::err("fork failed");
    }

    if (pid == 0) {
        if (!working_directory.empty()) {
            if (chdir(working_directory.c_str()) != 0) {
                _exit(127);
            }
        }
        dup2(out_pipe[1], STDOUT_FILENO);
        dup2(err_pipe[1], STDERR_FILENO);
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        execl(bash_path.c_str(), bash_path.c_str(), script.string().c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    close(out_pipe[1]);
    close(err_pipe[1]);
    fcntl(out_pipe[0], F_SETFL, O_NONBLOCK);
    fcntl(err_pipe[0], F_SETFL, O_NONBLOCK);

    ProcessOutput output;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(timeout_seconds > 0 ? timeout_seconds : 60);
    for (;;) {
        int status = 0;
        const pid_t waited = waitpid(pid, &status, WNOHANG);
        char buffer[4096];
        for (int fd : {out_pipe[0], err_pipe[0]}) {
            const ssize_t n = ::read(fd, buffer, sizeof(buffer));
            if (n > 0) {
                (fd == out_pipe[0] ? output.stdout_text : output.stderr_text)
                    .append(buffer, static_cast<std::size_t>(n));
            }
        }
        if (waited == pid) {
            if (WIFEXITED(status)) {
                output.exit_code = WEXITSTATUS(status);
            } else {
                output.exit_code = 1;
            }
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            close(out_pipe[0]);
            close(err_pipe[0]);
            fs::remove(script);
            return Result<ProcessOutput>::err("bash command timed out");
        }
        usleep(10000);
    }
    close(out_pipe[0]);
    close(err_pipe[0]);
    fs::remove(script);
    return Result<ProcessOutput>::ok(std::move(output));
}

#endif

}  // namespace

std::string resolve_bash_path() {
    if (const char* env = std::getenv("NAR_BASH"); env != nullptr && env[0] != '\0') {
        if (looks_like_bash(env)) {
            return env;
        }
    }

#if defined(_WIN32)
    const char* candidates[] = {
        R"(C:\Program Files\Git\bin\bash.exe)",
        R"(C:\Program Files\Git\usr\bin\bash.exe)",
        R"(C:\Program Files (x86)\Git\bin\bash.exe)",
    };
    for (const char* candidate : candidates) {
        if (looks_like_bash(candidate)) {
            return candidate;
        }
    }

    wchar_t buffer[MAX_PATH];
    const DWORD n = SearchPathW(nullptr, L"bash.exe", nullptr, MAX_PATH, buffer, nullptr);
    if (n > 0 && n < MAX_PATH) {
        const std::string found = from_wide(buffer);
        if (looks_like_bash(found)) {
            return found;
        }
    }
#else
    const char* candidates[] = {"/bin/bash", "/usr/bin/bash"};
    for (const char* candidate : candidates) {
        if (looks_like_bash(candidate)) {
            return candidate;
        }
    }
#endif

    return {};
}

ProcessRunner::ProcessRunner(std::string bash_path) : bash_path_(std::move(bash_path)) {
    if (bash_path_.empty()) {
        bash_path_ = resolve_bash_path();
    }
}

const std::string& ProcessRunner::bash_path() const noexcept {
    return bash_path_;
}

Result<ProcessOutput> ProcessRunner::run(const std::string& command,
                                         const std::string& working_directory,
                                         int timeout_seconds) const {
    if (bash_path_.empty()) {
        return Result<ProcessOutput>::err("bash executable not found");
    }
    if (command.empty()) {
        return Result<ProcessOutput>::err("command is empty");
    }
    if (!working_directory.empty()) {
        std::error_code ec;
        if (!fs::is_directory(fs::u8path(working_directory), ec) || ec) {
            return Result<ProcessOutput>::err("working_directory is invalid: " + working_directory);
        }
    }

#if defined(_WIN32)
    return run_windows(bash_path_, command, working_directory, timeout_seconds);
#else
    return run_posix(bash_path_, command, working_directory, timeout_seconds);
#endif
}

}  // namespace agent
