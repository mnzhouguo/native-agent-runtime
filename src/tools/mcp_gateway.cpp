#include "agent/mcp_gateway.h"

#include <nlohmann/json.hpp>
#include <utility>

namespace agent {
namespace {

using Json = nlohmann::json;

bool identifier_valid(const std::string& value) {
    if (value.empty())
        return false;
    for (const unsigned char c : value) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_'))
            return false;
    }
    return true;
}

Result<Json> request(HttpTransport& transport, const std::string& endpoint,
                     const std::string& workspace, const Json& body) {
    const auto response = transport.post_json(
        endpoint, {{"Content-Type", "application/json"}, {"X-Workspace-Id", workspace}},
        body.dump());
    if (!response.is_ok())
        return Result<Json>::err(response.error());
    if (response.value().status_code < 200 || response.value().status_code >= 300) {
        return Result<Json>::err("MCP 网关请求失败，HTTP " +
                                 std::to_string(response.value().status_code));
    }
    const auto data = Json::parse(response.value().body, nullptr, false);
    if (!data.is_object())
        return Result<Json>::err("MCP 网关返回了无效数据");
    return Result<Json>::ok(data);
}

} // namespace

Result<void> register_mcp_tools(ToolRegistry& registry, HttpTransport& transport,
                                const std::string& gateway_url, const std::string& workspace_id,
                                const std::string& agent_id) {
    if ((gateway_url.rfind("http://", 0) != 0 && gateway_url.rfind("https://", 0) != 0) ||
        !identifier_valid(workspace_id) || !identifier_valid(agent_id)) {
        return Result<void>::err("MCP 网关配置无效");
    }
    auto base = gateway_url;
    while (!base.empty() && base.back() == '/')
        base.pop_back();
    const auto endpoint = base + "/api/agent/employees/" + agent_id + "/mcp/tools";
    const auto listed = request(transport, endpoint + "/list", workspace_id, Json::object());
    if (!listed.is_ok())
        return Result<void>::err(listed.error());
    const auto& data = listed.value();
    if (!data.contains("items") || !data["items"].is_array() || !data.contains("errors") ||
        !data["errors"].is_array()) {
        return Result<void>::err("MCP 网关返回了无效的工具列表");
    }
    ToolRegistry refreshed;
    for (const auto& spec : registry.specs()) {
        if (spec.name.rfind("mcp_", 0) == 0) continue;
        const auto added = refreshed.register_tool(*registry.find(spec.name));
        if (!added.is_ok()) return added;
    }
    for (const auto& item : data["items"]) {
        if (!item.is_object() || !item.contains("connectorId") ||
            !item["connectorId"].is_string() || !item.contains("name") ||
            !item["name"].is_string() || !item.contains("inputSchema") ||
            !item["inputSchema"].is_object()) {
            return Result<void>::err("MCP 工具定义无效");
        }
        const auto connector = item["connectorId"].get<std::string>();
        const auto original = item["name"].get<std::string>();
        if (!identifier_valid(connector) || original.empty() ||
            item["inputSchema"].value("type", "") != "object")
            return Result<void>::err("MCP 工具标识无效");
        const auto name = item.value("gatewayName", std::string{});
        if (name.rfind("mcp_", 0) != 0 || name.size() > 64 || !identifier_valid(name))
            return Result<void>::err("MCP 网关返回了无效的工具名");
        Tool tool;
        tool.spec.name = name;
        if (item.contains("description") && item["description"].is_string()) {
            tool.spec.description = item["description"].get<std::string>();
        }
        tool.spec.parameters_json = item["inputSchema"].dump();
        tool.handler = [&transport, endpoint, workspace_id, connector,
                        original](const std::string& raw) {
            const auto arguments = Json::parse(raw, nullptr, false);
            if (!arguments.is_object())
                return Result<std::string>::err("MCP 工具参数不是 JSON 对象");
            const auto result =
                request(transport, endpoint + "/call", workspace_id,
                        {{"connectorId", connector}, {"name", original}, {"arguments", arguments}});
            if (!result.is_ok())
                return Result<std::string>::err(result.error());
            if (result.value().value("isError", false)) {
                return Result<std::string>::err(result.value().dump());
            }
            return Result<std::string>::ok(result.value().dump());
        };
        const auto added = refreshed.register_tool(std::move(tool));
        if (!added.is_ok())
            return added;
    }
    registry = std::move(refreshed);
    return Result<void>::ok();
}

} // namespace agent
