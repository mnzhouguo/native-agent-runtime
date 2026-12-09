#include "agent/openai_client.h"

#include <chrono>
#include <stdexcept>
#include <thread>
#include <utility>

namespace agent {
namespace openai {
std::string build_chat_completions_body(const ModelRequest& request, const std::string& default_model);
ModelResponse parse_chat_completions_response(const std::string& body);
}  // namespace openai

namespace {

std::string trim_trailing_slash(std::string value) {
    while (!value.empty() && value.back() == '/') {
        value.pop_back();
    }
    return value;
}

}  // namespace

OpenAiClient::OpenAiClient(
    HttpTransport& transport, std::string base_url, std::string api_key, std::string model)
    : transport_(&transport),
      base_url_(trim_trailing_slash(std::move(base_url))),
      api_key_(std::move(api_key)),
      model_(std::move(model)) {}

Result<ModelResponse> OpenAiClient::complete(const ModelRequest& request) {
    try {
        const std::string body = openai::build_chat_completions_body(request, model_);
        const std::vector<std::pair<std::string, std::string>> headers = {
            {"Content-Type", "application/json"},
            {"Authorization", "Bearer " + api_key_},
        };

        Result<HttpResponse> http = Result<HttpResponse>::err("unreachable");
        for (int attempt = 0; attempt < 4; ++attempt) {
            if (attempt > 0) {
                std::this_thread::sleep_for(std::chrono::seconds(2 * attempt));
            }
            http = transport_->post_json(base_url_ + "/chat/completions", headers, body, 120);
            if (!http.is_ok()) {
                if (attempt == 3) {
                    return Result<ModelResponse>::err(http.error());
                }
                continue;
            }
            const long status = http.value().status_code;
            if (status == 502 || status == 503 || status == 504) {
                if (attempt == 3) {
                    break;
                }
                continue;
            }
            break;
        }
        if (!http.is_ok()) {
            return Result<ModelResponse>::err(http.error());
        }
        if (http.value().status_code < 200 || http.value().status_code >= 300) {
            return Result<ModelResponse>::err(
                "http status " + std::to_string(http.value().status_code) + ": " + http.value().body);
        }

        return Result<ModelResponse>::ok(openai::parse_chat_completions_response(http.value().body));
    } catch (const std::exception& ex) {
        return Result<ModelResponse>::err(ex.what());
    }
}

}  // namespace agent
