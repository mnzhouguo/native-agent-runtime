#include "support/live_test_support.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

TEST(BashAgentTest, RealModelEditsMarkdownWithBashTool) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(nar_test::fixture_root())) << nar_test::fixture_root();

    const auto workspace = nar_test::make_temp_workspace("nar_bash_agent_");
    const auto target = workspace / "Qwen-32B.md";
    nar_test::copy_fixture("Qwen系列/Qwen-32B 官网信息总结.md", target);
    const auto original = nar_test::read_text_file(target);

    nar_test::LiveBashAgent live(workspace.string(), 12);
    const auto result = live.run(
        "请使用 bash 工具编辑工作区中的 Qwen-32B.md："
        "在文件末尾追加一节 `## 测试备注`，内容写一行 `由 native-agent-runtime 集成测试追加。`。"
        "保留原文所有内容与格式，完成后用 cat 验证。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    EXPECT_TRUE(nar_test::bash_tool_used(live.agent));

    const auto updated = nar_test::read_text_file(target);
    EXPECT_NE(updated.find("## 测试备注"), std::string::npos);
    EXPECT_NE(updated.find("由 native-agent-runtime 集成测试追加。"), std::string::npos);
    EXPECT_NE(updated.find("## 1 总览"), std::string::npos);
    EXPECT_NE(updated.find("QwQ-32B"), std::string::npos);
    EXPECT_GT(updated.size(), original.size());

    fs::remove_all(workspace);
}
