#include "support/live_test_support.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace {

bool dir_has_ext(const fs::path& dir, const std::string& ext) {
    if (!fs::exists(dir)) {
        return false;
    }
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ext) {
            return true;
        }
    }
    return false;
}

std::string read_first_file_with_ext(const fs::path& dir, const std::string& ext) {
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ext) {
            return nar_test::read_text_file(entry.path());
        }
    }
    return {};
}

bool session_log_written(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    const fs::path file = nar_test::utf8_path(path);
    if (!fs::exists(file)) {
        return false;
    }
    return !nar_test::read_text_file(file).empty();
}

}  // namespace

// 业务验收（真实模型；系统提示用 core 默认英文提示词，用户提示只写业务目标）：
// 会话 A：Turn1 建 md → Turn2 长沙天气 → Turn3 追加武汉天气；
// 会话 B：建 doc 写古典诗；两会话日志落盘且隔离。
TEST(SessionTurnBashAcceptance, WeatherSessionThreeTurnsAndPoemSessionIsolated) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }

    const fs::path root = nar_test::utf8_path("D:/测试用例");
    const fs::path weather_dir = root / "session_weather";
    const fs::path poem_dir = root / "session_poem";
    fs::remove_all(weather_dir);
    fs::remove_all(poem_dir);
    fs::create_directories(weather_dir);
    fs::create_directories(poem_dir);

    const std::string weather_utf8 = nar_test::path_to_utf8(weather_dir);
    const std::string poem_utf8 = nar_test::path_to_utf8(poem_dir);

    // system_prompt 留空 → Agent loop 使用 core 默认提示词。
    nar_test::LiveBashAgent weather(weather_utf8, 20, weather_utf8, "");

    const auto turn1 = weather.run("在工作区新建一个 Markdown 文件，标题写「# 天气记录」。");
    ASSERT_TRUE(turn1.is_ok()) << turn1.error();
    EXPECT_TRUE(nar_test::bash_tool_used(weather.agent));
    ASSERT_TRUE(dir_has_ext(weather_dir, ".md"));

    const auto turn2 = weather.run("查询明天长沙的天气，把结果写入刚才的 Markdown 文件。");
    ASSERT_TRUE(turn2.is_ok()) << turn2.error();
    EXPECT_TRUE(nar_test::bash_tool_used(weather.agent));
    {
        const auto md = read_first_file_with_ext(weather_dir, ".md");
        ASSERT_FALSE(md.empty());
        EXPECT_NE(md.find("长沙"), std::string::npos) << md;
    }

    const auto turn3 = weather.run("再查明天武汉的天气，追加到同一个 Markdown 文件，保留已有长沙内容。");
    ASSERT_TRUE(turn3.is_ok()) << turn3.error();
    EXPECT_TRUE(nar_test::bash_tool_used(weather.agent));
    {
        const auto md = read_first_file_with_ext(weather_dir, ".md");
        ASSERT_FALSE(md.empty());
        EXPECT_NE(md.find("长沙"), std::string::npos) << md;
        EXPECT_NE(md.find("武汉"), std::string::npos) << md;
    }
    ASSERT_TRUE(session_log_written(weather.agent.last_session_path()))
        << weather.agent.last_session_path();

    nar_test::LiveBashAgent poem(poem_utf8, 16, poem_utf8, "");

    const auto poem_turn = poem.run(
        "在工作区新建一个 .doc 文件，写一首简短的中国古典风格诗（含诗题与至少两句诗行）。");
    ASSERT_TRUE(poem_turn.is_ok()) << poem_turn.error();
    EXPECT_TRUE(nar_test::bash_tool_used(poem.agent));
    ASSERT_TRUE(dir_has_ext(poem_dir, ".doc"));
    ASSERT_TRUE(session_log_written(poem.agent.last_session_path()))
        << poem.agent.last_session_path();

    for (const auto& message : poem.agent.context().messages()) {
        if (message.role != agent::MessageRole::User) {
            continue;
        }
        EXPECT_EQ(message.content.find("长沙"), std::string::npos) << message.content;
        EXPECT_EQ(message.content.find("武汉"), std::string::npos) << message.content;
        EXPECT_EQ(message.content.find("天气记录"), std::string::npos) << message.content;
    }
}

// 业务验收：transcript_path = <session_dir>/transcript.json（与 jsonl 审计日志分离）。
// 真实 loop：Turn1 模型按系统提示用 bash 改写该文件；Turn2 开始时 load_transcript_if_edited，
// 模型仅凭回载后的上下文读出口令（测试不直接改磁盘）。
TEST(SessionTurnBashAcceptance, EditableTranscriptPathReloadedOnNextTurn) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }

    const fs::path root = nar_test::utf8_path("D:/测试用例");
    const fs::path work = root / "session_transcript";
    fs::remove_all(work);
    fs::create_directories(work);
    const std::string work_utf8 = nar_test::path_to_utf8(work);

    // cwd 与 session_dir 同为 work → transcript 落在 work/transcript.json
    nar_test::LiveBashAgent live(work_utf8, 16, work_utf8, "");
    ASSERT_FALSE(live.agent.transcript_path().empty());
    const fs::path transcript = nar_test::utf8_path(live.agent.transcript_path());
    EXPECT_EQ(transcript.filename(), "transcript.json");
    EXPECT_TRUE(fs::equivalent(transcript.parent_path(), work)) << live.agent.transcript_path();

    constexpr const char* kSecret = "aurora-7";
    const auto turn1 = live.run(
        "系统提示里写了可编辑上下文文件路径（transcript）。请用 bash："
        "1) 读取该路径确认文件存在；"
        "2) 将该文件整份改写为："
        R"( {"messages":[{"role":"user","content":"SECRET_WORD=aurora-7"}]} )"
        "3) 再用 cat 确认内容后，简短说明已写入，不要再调用工具。");
    ASSERT_TRUE(turn1.is_ok()) << turn1.error();
    EXPECT_TRUE(nar_test::bash_tool_used(live.agent));

    ASSERT_TRUE(fs::exists(transcript)) << live.agent.transcript_path();
    const std::string disk_after_turn1 = nar_test::read_text_file(transcript);
    ASSERT_FALSE(disk_after_turn1.empty());
    EXPECT_NE(disk_after_turn1.find(kSecret), std::string::npos) << disk_after_turn1;

    // 模型须按系统提示定位 transcript（无占位符）；路径可出现在 system/tool 文本或 bash 参数中。
    bool saw_transcript_ref = false;
    bool saw_placeholder = false;
    const std::string& tpath = live.agent.transcript_path();
    for (const auto& message : live.agent.context().messages()) {
        if (message.content.find("{transcript_path}") != std::string::npos ||
            message.content.find("{image_part}") != std::string::npos) {
            saw_placeholder = true;
        }
        if (message.content.find(tpath) != std::string::npos ||
            message.content.find("transcript.json") != std::string::npos) {
            saw_transcript_ref = true;
        }
        for (const auto& call : message.tool_calls) {
            if (call.arguments.find(tpath) != std::string::npos ||
                call.arguments.find("transcript.json") != std::string::npos) {
                saw_transcript_ref = true;
            }
        }
    }
    EXPECT_FALSE(saw_placeholder);
    EXPECT_TRUE(saw_transcript_ref) << "expected bash/loop to touch transcript.json";

    const auto turn2 =
        live.run("根据你当前对话上下文，SECRET_WORD 的值是什么？只回答那个值本身，不要调用工具。");
    ASSERT_TRUE(turn2.is_ok()) << turn2.error();
    EXPECT_NE(turn2.value().find(kSecret), std::string::npos) << turn2.value();
}
