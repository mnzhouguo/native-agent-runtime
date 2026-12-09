#pragma once

#include "agent/result.h"
#include "agent/types.h"

namespace agent {

class ModelClient {
public:
    virtual ~ModelClient() = default;
    [[nodiscard]] virtual Result<ModelResponse> complete(const ModelRequest& request) = 0;
};

}  // namespace agent
