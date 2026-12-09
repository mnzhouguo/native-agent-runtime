#pragma once

#include "agent/http_transport.h"

namespace agent {

class CurlHttpTransport final : public HttpTransport {
public:
    CurlHttpTransport();
    ~CurlHttpTransport() override;

    [[nodiscard]] Result<HttpResponse> post_json(
        const std::string& url,
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::string& body,
        long timeout_seconds = 60) override;
};

}  // namespace agent
