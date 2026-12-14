#pragma once

#include "agent/http_transport.h"
#include "agent/result.h"
#include "agent/tool.h"

#include <string>

namespace agent {

[[nodiscard]] Result<void> register_mcp_tools(ToolRegistry& registry, HttpTransport& transport,
                                              const std::string& gateway_url,
                                              const std::string& workspace_id,
                                              const std::string& agent_id);

} // namespace agent
