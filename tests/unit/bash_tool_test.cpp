#include "agent/bash_tool.h"
#include "agent/tool.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

TEST(BashToolTest, ExecutesCommandsAndReportsFailures) {
    agent::ProcessRunner runner;
    ASSERT_FALSE(runner.bash_path().empty()) << "bash not found; set NAR_BASH";

    const auto workspace =
        fs::temp_directory_path() /
        ("nar_bash_tool_" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(workspace);
    const auto note = workspace / "note.md";
    {
        std::ofstream out(note, std::ios::binary);
        out << "# Hello\n";
    }

    agent::ToolRegistry registry;
    ASSERT_TRUE(registry.register_tool(agent::make_bash_tool(runner, workspace.string())).is_ok());

    agent::ToolExecutor executor(registry);
    const auto read = executor.execute(agent::ToolCall{
        "1",
        "bash",
        R"({"command":"cat note.md"})",
    });
    EXPECT_FALSE(read.is_error) << read.content;
    EXPECT_NE(read.content.find("Hello"), std::string::npos);

    const auto fail = executor.execute(agent::ToolCall{
        "2",
        "bash",
        R"({"command":"cat missing-file-should-not-exist.md"})",
    });
    EXPECT_TRUE(fail.is_error);
    EXPECT_NE(fail.content.find("exit_code"), std::string::npos);

    fs::remove_all(workspace);
}
