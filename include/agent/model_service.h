#pragma once

#include "agent/model_client.h"

#include <memory>
#include <string>

namespace agent {

// 全局唯一的 LLM 配置与客户端：base_url / api_key / model 只在这里读取与持有。
class ModelService {
public:
    static ModelService& instance();

    // 从环境变量 NAR_BASE_URL / NAR_API_KEY / NAR_MODEL 加载（可重复调用以刷新）。
    void configure_from_env();
    void configure(std::string base_url, std::string api_key, std::string model);

    [[nodiscard]] bool has_api_key() const noexcept;
    [[nodiscard]] const std::string& base_url() const noexcept;
    [[nodiscard]] const std::string& api_key() const noexcept;
    [[nodiscard]] const std::string& model() const noexcept;
    [[nodiscard]] ModelClient& client();

    ModelService(const ModelService&) = delete;
    ModelService& operator=(const ModelService&) = delete;

private:
    ModelService();
    void rebuild_client();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace agent
