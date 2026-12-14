#include "agent/curl_http_transport.h"
#include "agent/mcp_gateway.h"
#include "agent/message.h"
#include "agent/tool.h"

#include <cstdlib>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>

TEST(McpGatewayAcceptance, ReadsARealProductDocumentThroughTheRegisteredMcpTool) {
    const char* gateway = std::getenv("NAR_MCP_GATEWAY_URL");
    const char* workspace = std::getenv("NAR_MCP_WORKSPACE_ID");
    const char* agent_id = std::getenv("NAR_MCP_AGENT_ID");
    const char* document_url = std::getenv("NAR_MCP_DOCUMENT_URL");
    const char* empty_agent = std::getenv("NAR_MCP_EMPTY_AGENT_ID");
    if (!gateway) GTEST_SKIP() << "NAR_MCP_GATEWAY_URL is required";
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(agent_id, nullptr);
    ASSERT_NE(document_url, nullptr);
    ASSERT_NE(empty_agent, nullptr);

    agent::CurlHttpTransport transport;
    agent::ToolRegistry tools;
    const auto connected =
        agent::register_mcp_tools(tools, transport, gateway, workspace, agent_id);
    ASSERT_TRUE(connected.is_ok()) << connected.error();
    const auto count = tools.size();
    const auto refreshed =
        agent::register_mcp_tools(tools, transport, gateway, workspace, agent_id);
    ASSERT_TRUE(refreshed.is_ok()) << refreshed.error();
    ASSERT_EQ(tools.size(), count);

    std::string fetch_tool;
    for (const auto& spec : tools.specs()) {
        if (spec.name.find("fetch_content") != std::string::npos) {
            fetch_tool = spec.name;
            break;
        }
    }
    ASSERT_FALSE(fetch_tool.empty()) << "真实 MCP 服务未提供 fetch_content 工具";
    const agent::ToolCall call{"product-doc", fetch_tool,
                               nlohmann::json{{"url", document_url}}.dump()};
    const auto result = agent::ToolExecutor(tools).execute(call);
    ASSERT_FALSE(result.is_error) << result.content;
    EXPECT_NE(result.content.find("OpenHarmony"), std::string::npos) << result.content;

    const auto failed = agent::ToolExecutor(tools).execute({"missing-url", fetch_tool, "{}"});
    ASSERT_TRUE(failed.is_error);
    agent::Context context;
    context.add_tool_result(result);
    context.add_tool_result(failed);
    EXPECT_FALSE(context.messages()[0].is_error);
    EXPECT_TRUE(context.messages()[1].is_error);

    const auto changed = agent::register_mcp_tools(tools, transport, gateway, workspace, empty_agent);
    ASSERT_TRUE(changed.is_ok()) << changed.error();
    EXPECT_FALSE(tools.contains(fetch_tool));
}
