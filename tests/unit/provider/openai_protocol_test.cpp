#include "agent/http_transport.h"
#include "agent/openai_client.h"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

namespace {

class FakeHttpTransport final : public agent::HttpTransport {
public:
    agent::Result<agent::HttpResponse> post_json(
        const std::string& url,
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::string& body,
        long) override {
        last_url = url;
        last_headers = headers;
        last_body = body;

        nlohmann::json response{
            {"choices",
             nlohmann::json::array(
                 {{{"message",
                    {{"role", "assistant"},
                     {"content", nullptr},
                     {"tool_calls",
                      nlohmann::json::array(
                          {{{"id", "call_1"},
                            {"type", "function"},
                            {"function", {{"name", "get_device_info"}, {"arguments", "{}"}}}},
                           {{"id", "call_2"},
                            {"type", "function"},
                            {"function",
                             {{"name", "get_memory_usage"}, {"arguments", "{}"}}}}})}}}}})}};
        return agent::Result<agent::HttpResponse>::ok(
            agent::HttpResponse{200, response.dump()});
    }

    std::string last_url;
    std::vector<std::pair<std::string, std::string>> last_headers;
    std::string last_body;
};

}  // namespace

TEST(OpenAiProtocolTest, SerializesToolsAndParsesToolCalls) {
    FakeHttpTransport transport;
    agent::OpenAiClient client(transport, "https://example.com/v1/", "test-key", "demo-model");

    agent::ModelRequest request;
    request.messages = {
        agent::Message{agent::MessageRole::User, "check device"},
    };
    request.tools = {
        agent::ToolSpec{"get_device_info", "device", R"({"type":"object","properties":{}})"},
        agent::ToolSpec{"get_memory_usage", "memory", R"({"type":"object","properties":{}})"},
    };

    const auto result = client.complete(request);
    ASSERT_TRUE(result.is_ok()) << result.error();
    ASSERT_EQ(result.value().tool_calls.size(), 2u);
    EXPECT_EQ(result.value().tool_calls[0].id, "call_1");
    EXPECT_EQ(result.value().tool_calls[0].name, "get_device_info");
    EXPECT_EQ(result.value().tool_calls[1].name, "get_memory_usage");

    EXPECT_EQ(transport.last_url, "https://example.com/v1/chat/completions");
    const auto body = nlohmann::json::parse(transport.last_body);
    EXPECT_EQ(body.at("model"), "demo-model");
    ASSERT_EQ(body.at("tools").size(), 2u);
    EXPECT_EQ(body.at("tools")[0].at("function").at("name"), "get_device_info");
}
