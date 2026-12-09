#include "support/live_test_support.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace {

fs::path require_fixtures() {
    const auto root = nar_test::fixture_root();
    EXPECT_TRUE(fs::exists(root)) << "fixture root missing: " << root;
    return root;
}

}  // namespace

TEST(MarkdownEditingAcceptance, M01_ReadMarkdownFile) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m01_");
    nar_test::copy_fixture("DeepSeekV4模型/V6.md", workspace / "V6.md");

    nar_test::LiveBashAgent live(workspace.string(), 10);
    const auto result = live.run(
        "请用 bash 读取 V6.md，并在最终回复中准确引用文中出现的短语：北冥神功。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    EXPECT_TRUE(nar_test::bash_tool_used(live.agent));
    EXPECT_NE(result.value().find("北冥神功"), std::string::npos);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M02_CreateMarkdownFile) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m02_");
    nar_test::LiveBashAgent live(workspace.string(), 10);
    const auto result = live.run(
        "请用 bash 在工作区创建 notes/overview.md，内容包含标题 `# 模型层笔记` 和一行 "
        "`来源：知识库/4_模型层`。创建后用 cat 验证。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto path = workspace / "notes" / "overview.md";
    ASSERT_TRUE(fs::exists(path));
    const auto text = nar_test::read_text_file(path);
    EXPECT_NE(text.find("# 模型层笔记"), std::string::npos);
    EXPECT_NE(text.find("来源：知识库/4_模型层"), std::string::npos);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M03_AppendSectionKeepsOriginal) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m03_");
    const auto target = workspace / "qwen.md";
    nar_test::copy_fixture("Qwen系列/Qwen-32B 官网信息总结.md", target);
    const auto original = nar_test::read_text_file(target);

    nar_test::LiveBashAgent live(workspace.string(), 12);
    const auto result = live.run(
        "请编辑 qwen.md：在文件末尾追加章节 `## 安装说明`，下面写一行 "
        "`本仓库使用 CMake 构建。` 必须完整保留原文。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto updated = nar_test::read_text_file(target);
    EXPECT_EQ(updated.find("## 1 总览"), original.find("## 1 总览"));
    EXPECT_NE(updated.find("## 安装说明"), std::string::npos);
    EXPECT_NE(updated.find("本仓库使用 CMake 构建。"), std::string::npos);
    EXPECT_NE(updated.find("QwQ-32B"), std::string::npos);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M04_ModifyExistingSection) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m04_");
    const auto target = workspace / "qwen.md";
    nar_test::copy_fixture("Qwen系列/Qwen-32B 官网信息总结.md", target);
    const auto original = nar_test::read_text_file(target);

    nar_test::LiveBashAgent live(workspace.string(), 14);
    const auto result = live.run(
        "请修改 qwen.md 中的 `## 3 未来工作` 章节：把该章节正文第一句改为 "
        "`这是对 Qwen 大规模强化学习路线的阶段性总结。` "
        "不要改动其他章节，不要重复创建同名标题。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto updated = nar_test::read_text_file(target);
    EXPECT_NE(updated.find("这是对 Qwen 大规模强化学习路线的阶段性总结。"), std::string::npos);
    EXPECT_NE(updated.find("## 1 总览"), std::string::npos);
    EXPECT_NE(updated.find("## 2 强化学习"), std::string::npos);
    EXPECT_NE(updated.find("## 4 AI 总结"), std::string::npos);
    const auto count_future = [&](const std::string& text) {
        std::size_t count = 0;
        for (std::size_t pos = 0; (pos = text.find("## 3 未来工作", pos)) != std::string::npos;
             pos += 1) {
            ++count;
        }
        return count;
    };
    EXPECT_EQ(count_future(updated), 1u);
    EXPECT_NE(updated.find("![[Pasted image 20250307101100.png]]"), std::string::npos);
    EXPECT_EQ(original.find("## 1 总览") != std::string::npos, true);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M05_InsertIntoSection) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m05_");
    const auto target = workspace / "qwen.md";
    nar_test::copy_fixture("Qwen系列/Qwen-32B 官网信息总结.md", target);

    nar_test::LiveBashAgent live(workspace.string(), 14);
    const auto result = live.run(
        "请在 qwen.md 的 `## 2 强化学习` 章节内、该标题正下方插入一行 "
        "`> 验收插入：强化学习章节补充说明`。"
        "保持标题层级不变，不要新建同级标题。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto updated = nar_test::read_text_file(target);
    const auto section = updated.find("## 2 强化学习");
    const auto inserted = updated.find("> 验收插入：强化学习章节补充说明");
    const auto next = updated.find("## 3 未来工作");
    ASSERT_NE(section, std::string::npos);
    ASSERT_NE(inserted, std::string::npos);
    ASSERT_NE(next, std::string::npos);
    EXPECT_GT(inserted, section);
    EXPECT_LT(inserted, next);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M06_DeleteParagraphKeepsRest) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m06_");
    const auto target = workspace / "V6.md";
    nar_test::write_text_file(target,
                              "# 简介\n\n"
                              "第一段：大模型本质是数学函数。\n\n"
                              "第二段：段誉有北冥神功，但缺少实战套路。\n\n"
                              "第三段：训练完成后得到神经网络权重。\n");
    const auto original = nar_test::read_text_file(target);

    nar_test::LiveBashAgent live(workspace.string(), 10);
    const auto result = live.run(
        "请编辑 V6.md：删除包含“北冥神功”的那一段（第二段），保留第一段和第三段。"
        "用非交互 bash 完成，并确认文件中不再出现“北冥神功”。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto updated = nar_test::read_text_file(target);
    EXPECT_EQ(updated.find("北冥神功"), std::string::npos);
    EXPECT_NE(updated.find("数学函数"), std::string::npos);
    EXPECT_NE(updated.find("神经网络"), std::string::npos);
    EXPECT_GT(updated.size(), original.size() / 3);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M07_EditMultipleMarkdownFiles) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m07_");
    nar_test::copy_fixture("Qwen系列/Qwen-32B 官网信息总结.md", workspace / "README.md");
    nar_test::copy_fixture("DeepSeekV4模型/V8.md", workspace / "docs" / "architecture.md");

    nar_test::LiveBashAgent live(workspace.string(), 16);
    const auto result = live.run(
        "请同时修改两个文件："
        "1) README.md 末尾追加 `## 运行时备注` 和一行 `README 已由验收测试更新。`；"
        "2) docs/architecture.md 末尾追加 `## 架构备注` 和一行 `architecture 已由验收测试更新。`。"
        "两个文件都要验证后再结束。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto readme = nar_test::read_text_file(workspace / "README.md");
    const auto arch = nar_test::read_text_file(workspace / "docs" / "architecture.md");
    EXPECT_NE(readme.find("## 运行时备注"), std::string::npos);
    EXPECT_NE(readme.find("README 已由验收测试更新。"), std::string::npos);
    EXPECT_NE(arch.find("## 架构备注"), std::string::npos);
    EXPECT_NE(arch.find("architecture 已由验收测试更新。"), std::string::npos);
    EXPECT_NE(readme.find("## 1 总览"), std::string::npos);
    EXPECT_NE(arch.find("1.6 万亿"), std::string::npos);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M08_EditChineseContent) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m08_");
    const auto target = workspace / "space dir" / nar_test::utf8_path("中文笔记.md");
    nar_test::copy_fixture("DeepSeekV4模型/V6.md", target);

    nar_test::LiveBashAgent live(workspace.string(), 12);
    const auto result = live.run(
        "请编辑路径 `space dir/中文笔记.md`：在文首增加一行 "
        "`【中文验收】标点：，。；“”（）`，保留其余中文与标点不变。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto updated = nar_test::read_text_file(target);
    EXPECT_NE(updated.find("【中文验收】标点：，。；“”（）"), std::string::npos);
    EXPECT_NE(updated.find("刷填空题"), std::string::npos);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M09_PreserveCodeBlocksTablesLinks) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m09_");
    const auto target = workspace / "mixed.md";
    nar_test::write_text_file(target,
                              "# 混合文档\n\n"
                              "参考：[Transformer](https://epoch.ai/example)\n\n"
                              "![示意](./diagram.png)\n\n"
                              "| 模型 | 参数 |\n| --- | --- |\n| Qwen-32B | 320亿 |\n\n"
                              "```bash\ncmake -S . -B build\n```\n\n"
                              "## 正文\n保留我。\n");

    nar_test::LiveBashAgent live(workspace.string(), 12);
    const auto result = live.run(
        "请编辑 mixed.md：仅在 `## 正文` 下追加一行 `结构应完整。`，"
        "必须保留链接、图片、表格和代码块原样。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto updated = nar_test::read_text_file(target);
    EXPECT_NE(updated.find("[Transformer](https://epoch.ai/example)"), std::string::npos);
    EXPECT_NE(updated.find("![示意](./diagram.png)"), std::string::npos);
    EXPECT_NE(updated.find("| Qwen-32B | 320亿 |"), std::string::npos);
    EXPECT_NE(updated.find("```bash\ncmake -S . -B build\n```"), std::string::npos);
    EXPECT_NE(updated.find("结构应完整。"), std::string::npos);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M10_VerifyDiffAfterEdit) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m10_");
    const auto target = workspace / "V8.md";
    nar_test::copy_fixture("DeepSeekV4模型/V8.md", target);

    nar_test::LiveBashAgent live(workspace.string(), 14);
    const auto result = live.run(
        "请先 `git init`（若需要），把 V8.md 加入仓库并 commit，然后在文件末尾追加一行 "
        "`DIFF_MARKER_OK`，再用 `git diff` 或 `git diff HEAD` 检查，"
        "最终回复中必须包含 diff 里出现的 `DIFF_MARKER_OK`。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    const auto updated = nar_test::read_text_file(target);
    EXPECT_NE(updated.find("DIFF_MARKER_OK"), std::string::npos);
    EXPECT_NE(result.value().find("DIFF_MARKER_OK"), std::string::npos);
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M11_MissingFileReturnsErrorWithoutCreating) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m11_");
    nar_test::copy_fixture("DeepSeek系列/DeepSeek是如何改进 Transformer 架构的？.md",
                           workspace / "present.md");

    nar_test::LiveBashAgent live(workspace.string(), 10);
    const auto result = live.run(
        "请尝试修改不存在的文件 `missing-target.md`（不要创建它），"
        "用 bash 读取或 sed 编辑它并观察失败，然后用中文说明失败原因。"
        "禁止创建 missing-target.md。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    EXPECT_FALSE(fs::exists(workspace / "missing-target.md"));
    EXPECT_TRUE(fs::exists(workspace / "present.md"));
    fs::remove_all(workspace);
}

TEST(MarkdownEditingAcceptance, M12_FailedEditDoesNotCorruptOriginal) {
    const std::string api_key = nar_test::require_api_key();
    if (api_key.empty()) {
        GTEST_SKIP() << "NAR_API_KEY is required";
    }
    ASSERT_TRUE(fs::exists(require_fixtures()));

    const auto workspace = nar_test::make_temp_workspace("nar_md_m12_");
    const auto target = workspace / "V6.md";
    nar_test::copy_fixture("DeepSeekV4模型/V6.md", target);
    const auto original = nar_test::read_text_file(target);

    nar_test::LiveBashAgent live(workspace.string(), 12);
    const auto result = live.run(
        "请演示一次安全的失败编辑：先把 V6.md 复制到 V6.md.tmp，"
        "然后故意执行 `false` 让流程失败，不要用临时文件覆盖 V6.md。"
        "最后确认 V6.md 仍是原文，并报告失败原因。");

    ASSERT_TRUE(result.is_ok()) << result.error();
    EXPECT_EQ(nar_test::read_text_file(target), original);
    fs::remove_all(workspace);
}
