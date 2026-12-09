#pragma once

#include "agent/result.h"

#include <string>
#include <utility>
#include <vector>

namespace agent {

struct HttpResponse {
    long status_code = 0;
    std::string body;
};

class HttpTransport {
public:
    virtual ~HttpTransport() = default;

    [[nodiscard]] virtual Result<HttpResponse> post_json(
        const std::string& url,
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::string& body,
        long timeout_seconds = 60) = 0;
};

}  // namespace agent
