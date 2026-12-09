#include "agent/message.h"

#include <gtest/gtest.h>

TEST(MessageContextTest, PreservesConversationOrderAndToolCallBinding) {
    agent::Context context;
    context.add(agent::Message{agent::MessageRole::System, "You are helpful."});
    context.add(agent::Message{agent::MessageRole::User, "Check device memory."});

    agent::Message assistant;
    assistant.role = agent::MessageRole::Assistant;
    assistant.tool_calls = {
        agent::ToolCall{"call_1", "get_device_info", "{}"},
        agent::ToolCall{"call_2", "get_memory_usage", "{}"},
    };
    context.add(std::move(assistant));

    context.add_tool_result(agent::ToolResult{"call_1", "get_device_info", R"({"os":"Windows"})"});
    context.add_tool_result(agent::ToolResult{"call_2", "get_memory_usage", R"({"used_mb":4096})"});
    context.add(agent::Message{agent::MessageRole::Assistant, "Device is Windows with 4096MB used."});

    const auto& messages = context.messages();
    ASSERT_EQ(messages.size(), 6u);
    EXPECT_EQ(messages[0].role, agent::MessageRole::System);
    EXPECT_EQ(messages[1].role, agent::MessageRole::User);
    EXPECT_EQ(messages[2].role, agent::MessageRole::Assistant);
    ASSERT_EQ(messages[2].tool_calls.size(), 2u);
    EXPECT_EQ(messages[2].tool_calls[0].id, "call_1");
    EXPECT_EQ(messages[2].tool_calls[1].id, "call_2");
    EXPECT_EQ(messages[3].role, agent::MessageRole::Tool);
    EXPECT_EQ(messages[3].tool_call_id, "call_1");
    EXPECT_EQ(messages[3].name, "get_device_info");
    EXPECT_EQ(messages[4].tool_call_id, "call_2");
    EXPECT_EQ(messages[5].content, "Device is Windows with 4096MB used.");
}
