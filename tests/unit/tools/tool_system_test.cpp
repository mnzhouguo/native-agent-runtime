#include "agent/tool.h"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

TEST(ToolSystemTest, RegistersQueriesAndExecutesToolsWithErrorCapture) {
    agent::ToolRegistry registry;

    const auto register_ok = registry.register_tool(agent::Tool{
        agent::ToolSpec{"add", "Add two numbers", R"({"type":"object"})"},
        [](const std::string& args) -> agent::Result<std::string> {
            if (args.find("\"a\"") == std::string::npos) {
                return agent::Result<std::string>::err("missing a");
            }
            return agent::Result<std::string>::ok(R"({"sum":3})");
        },
    });
    ASSERT_TRUE(register_ok.is_ok());

    const auto duplicate = registry.register_tool(agent::Tool{
        agent::ToolSpec{"add", "dup", "{}"},
        [](const std::string&) { return agent::Result<std::string>::ok("{}"); },
    });
    EXPECT_FALSE(duplicate.is_ok());
    EXPECT_TRUE(registry.contains("add"));
    EXPECT_FALSE(registry.contains("missing"));
    ASSERT_EQ(registry.specs().size(), 1u);
    EXPECT_EQ(registry.specs()[0].name, "add");

    agent::ToolExecutor executor(registry);
    const auto ok = executor.execute(agent::ToolCall{"1", "add", R"({"a":1,"b":2})"});
    EXPECT_FALSE(ok.is_error);
    EXPECT_EQ(ok.tool_call_id, "1");
    EXPECT_NE(ok.content.find("\"sum\":3"), std::string::npos);

    const auto bad_args = executor.execute(agent::ToolCall{"2", "add", "{}"});
    EXPECT_TRUE(bad_args.is_error);
    EXPECT_EQ(bad_args.tool_call_id, "2");

    const auto missing = executor.execute(agent::ToolCall{"3", "nope", "{}"});
    EXPECT_TRUE(missing.is_error);
    EXPECT_EQ(missing.name, "nope");

    const auto boom_reg = registry.register_tool(agent::Tool{
        agent::ToolSpec{"boom", "throws", "{}"},
        [](const std::string&) -> agent::Result<std::string> {
            throw std::runtime_error("explode");
        },
    });
    ASSERT_TRUE(boom_reg.is_ok());
    const auto boom = executor.execute(agent::ToolCall{"4", "boom", "{}"});
    EXPECT_TRUE(boom.is_error);
    EXPECT_NE(boom.content.find("explode"), std::string::npos);
}
