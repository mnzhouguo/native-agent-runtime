#pragma once

#include "agent/http_transport.h"
#include "agent/model_client.h"

#include <string>

namespace agent {

class OpenAiClient final : public ModelClient {
public:
    OpenAiClient(HttpTransport& transport, std::string base_url, std::string api_key, std::string model);

    [[nodiscard]] Result<ModelResponse> complete(const ModelRequest& request) override;

private:
    HttpTransport* transport_;
    std::string base_url_;
    std::string api_key_;
    std::string model_;
};

}  // namespace agent
