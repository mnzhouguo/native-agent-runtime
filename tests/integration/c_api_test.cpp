#include "agent/nar_c_api.h"

#include "support/live_test_support.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

TEST(NarCApiTest, FormatsProviderFailuresForChatWithoutExposingResponseBodies) {
    const char* timeout = "http status 504: <html><head><title>504 Gateway Time-out</title></head>"
                          "<body><center>openresty</center></body></html>";
    EXPECT_STREQ(nar_user_error_message(timeout), "模型服务响应超时。请稍后在当前对话中发送“继续”。");
    EXPECT_NE(std::string(nar_user_error_message("http status 401: private detail")).find("密钥"), std::string::npos);
    EXPECT_NE(std::string(nar_user_error_message("http status 429: private detail")).find("频繁"), std::string::npos);
    EXPECT_EQ(std::string(nar_user_error_message("unexpected private detail")).find("private"), std::string::npos);
}

namespace {
thread_local std::vector<int> tool_activity;
void record_activity(int active) { tool_activity.push_back(active); }
}

TEST(NarCApiTest, CanEditMarkdownThroughSharedAbiWithBash) {
    if (nar_test::require_api_key().empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }

    const auto workspace = nar_test::make_temp_workspace("nar_capi_md_");
    NarAgent* agent = nar_agent_create(workspace.string().c_str());
    ASSERT_NE(agent, nullptr);
    tool_activity.clear();
    nar_agent_set_tool_activity_callback(agent, record_activity);

    const char* reply = nar_agent_run(
        agent,
        "请用 bash 在工作区创建 notes/overview.md，内容包含标题 `# 模型层笔记` 和一行 "
        "`来源：知识库/4_模型层`。创建后用 cat 验证。");
    ASSERT_NE(reply, nullptr) << nar_agent_last_error(agent);
    ASSERT_GE(tool_activity.size(), 2u);
    ASSERT_EQ(tool_activity.size() % 2, 0u);
    for (size_t i = 0; i < tool_activity.size(); ++i) {
        EXPECT_EQ(tool_activity[i], i % 2 == 0 ? 1 : 0);
    }

    const char* trace = nar_agent_last_trace(agent);
    ASSERT_NE(trace, nullptr);
    EXPECT_NE(std::string(trace).find("\"name\":\"bash\""), std::string::npos) << trace;

    const auto path = workspace / "notes" / "overview.md";
    ASSERT_TRUE(fs::exists(path));
    const auto text = nar_test::read_text_file(path);
    EXPECT_NE(text.find("# 模型层笔记"), std::string::npos);
    EXPECT_NE(text.find("来源：知识库/4_模型层"), std::string::npos);

    nar_agent_destroy(agent);
    fs::remove_all(workspace);
}
