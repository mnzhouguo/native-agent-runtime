#include "agent/compaction.h"
#include "support/live_test_support.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {

// 1x1 红色 PNG（真实像素数据，非占位）。
constexpr const char* kRedPngBase64 =
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==";

void write_text(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

}  // namespace

// 真实模型：上下文超 token 阈值后，框架用模型摘要压缩；早期关键事实仍可通过摘要被回答。
TEST(CompactionImageAcceptance, SummarizesOversizedContextWithRealModel) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }

    const fs::path work = nar_test::utf8_path("D:/测试用例") / "session_compact";
    fs::remove_all(work);
    fs::create_directories(work);
    const std::string work_utf8 = nar_test::path_to_utf8(work);

    // 低阈值 + 小 keep，迫使早期事实进入摘要而非保留原文。
    nar_test::LiveBashAgent live(work_utf8, 8, work_utf8, "", 900, 180);
    ASSERT_FALSE(live.agent.transcript_path().empty());

    std::ostringstream transcript;
    transcript << R"({"messages":[)";
    transcript << R"({"role":"system","content":"You are a coding agent."},)";
    transcript << R"({"role":"user","content":"IMPORTANT_FACT=nebula-42. Remember this exact token."},)";
    transcript << R"({"role":"assistant","content":"Understood, I will remember IMPORTANT_FACT=nebula-42."},)";
    for (int i = 0; i < 40; ++i) {
        transcript << R"({"role":"user","content":"padding noise line )" << i
                   << " xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                      "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                      R"("},)";
        transcript << R"({"role":"assistant","content":"ack )" << i << R"("})";
        if (i + 1 < 40) {
            transcript << ",";
        }
    }
    transcript << "]}";
    write_text(nar_test::utf8_path(live.agent.transcript_path()), transcript.str());

    const auto before = nar_test::read_text_file(nar_test::utf8_path(live.agent.transcript_path()));
    ASSERT_GT(before.size(), 2000u);

    const auto result =
        live.run("根据当前对话上下文，IMPORTANT_FACT 的值是什么？只回答那个值本身，不要调用工具。");
    ASSERT_TRUE(result.is_ok()) << result.error();
    EXPECT_NE(result.value().find("nebula-42"), std::string::npos) << result.value();

    bool saw_summary = false;
    for (const auto& message : live.agent.context().messages()) {
        if (message.content.find("<summary>") != std::string::npos ||
            message.content.find("compacted into the following summary") != std::string::npos) {
            saw_summary = true;
            EXPECT_NE(message.content.find("nebula-42"), std::string::npos) << message.content;
            break;
        }
    }
    EXPECT_TRUE(saw_summary) << "expected FreeHand-style summary message in context";
    EXPECT_LT(agent::estimate_messages_tokens(live.agent.context().messages()), 5000u);
}

// 真实链路：把真实 1x1 PNG 写入 transcript 后下一 Turn 必须回载为 image_url part 并发给模型。
// 上游支持 vision 则回答颜色；不支持则错误须明确拒图（证明图片已进入真实请求）。
TEST(CompactionImageAcceptance, RealImageInTranscriptVisibleToModel) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }

    const fs::path work = nar_test::utf8_path("D:/测试用例") / "session_image";
    fs::remove_all(work);
    fs::create_directories(work);
    const std::string work_utf8 = nar_test::path_to_utf8(work);

    nar_test::LiveBashAgent live(work_utf8, 6, work_utf8, "");
    const auto ping = live.run("ping");
    ASSERT_TRUE(ping.is_ok()) << ping.error();

    const std::string image_url = std::string("data:image/png;base64,") + kRedPngBase64;
    std::ostringstream body;
    body << R"({
  "messages": [
    {
      "role": "user",
      "content": [
        {"type": "text", "text": "What is the dominant color of this 1x1 pixel image? Reply with one English color word only."},
        {"type": "image_url", "image_url": {"url": ")"
        << image_url << R"(", "detail": "auto"}}
      ]
    }
  ]
})";
    write_text(nar_test::utf8_path(live.agent.transcript_path()), body.str());

    const auto answer = live.run("Answer using the image already in your context. One word only.");

    bool saw_image_part = false;
    for (const auto& message : live.agent.context().messages()) {
        for (const auto& part : message.parts) {
            if (part.type == "image_url" && part.image_url.find(kRedPngBase64) != std::string::npos) {
                saw_image_part = true;
            }
        }
    }
    EXPECT_TRUE(saw_image_part) << "real PNG must be reloaded into Message.parts";

    if (answer.is_ok()) {
        std::string lower = answer.value();
        for (char& c : lower) {
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c - 'A' + 'a');
            }
        }
        EXPECT_TRUE(lower.find("red") != std::string::npos || lower.find("pink") != std::string::npos ||
                    lower.find("magenta") != std::string::npos)
            << answer.value();
        return;
    }

    const std::string& err = answer.error();
    EXPECT_TRUE(err.find("图片") != std::string::npos || err.find("image") != std::string::npos ||
                err.find("vision") != std::string::npos || err.find("multimodal") != std::string::npos)
        << err;
}
