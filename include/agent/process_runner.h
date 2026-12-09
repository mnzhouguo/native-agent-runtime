#pragma once

#include "agent/result.h"

#include <string>

namespace agent {

struct ProcessOutput {
    int exit_code = -1;
    std::string stdout_text;
    std::string stderr_text;
};

class ProcessRunner {
public:
    explicit ProcessRunner(std::string bash_path = {});

    [[nodiscard]] const std::string& bash_path() const noexcept;
    [[nodiscard]] Result<ProcessOutput> run(const std::string& command,
                                            const std::string& working_directory = {},
                                            int timeout_seconds = 60) const;

private:
    std::string bash_path_;
};

[[nodiscard]] std::string resolve_bash_path();

}  // namespace agent
