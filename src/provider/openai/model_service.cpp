#include "agent/model_service.h"

#include "agent/curl_http_transport.h"
#include "agent/openai_client.h"

#include <cstdlib>
#include <memory>
#include <mutex>
#include <utility>

namespace agent {
namespace {

constexpr const char* kDefaultBaseUrl = "https://llm.talkweb.com.cn/v1";
constexpr const char* kDefaultModel = "gpt-6-astra";

std::string env_or(const char* name, const char* fallback) {
    const char* value = std::getenv(name);
    return (value == nullptr || value[0] == '\0') ? fallback : value;
}

}  // namespace

struct ModelService::Impl {
    std::mutex mutex;
    CurlHttpTransport transport;
    std::unique_ptr<OpenAiClient> client;
    std::string base_url = kDefaultBaseUrl;
    std::string api_key;
    std::string model = kDefaultModel;
};

ModelService::ModelService() : impl_(std::make_unique<Impl>()) {
    configure_from_env();
}

ModelService& ModelService::instance() {
    static ModelService service;
    return service;
}

void ModelService::rebuild_client() {
    impl_->client = std::make_unique<OpenAiClient>(
        impl_->transport, impl_->base_url, impl_->api_key, impl_->model);
}

void ModelService::configure(std::string base_url, std::string api_key, std::string model) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!base_url.empty()) {
        impl_->base_url = std::move(base_url);
    }
    impl_->api_key = std::move(api_key);
    if (!model.empty()) {
        impl_->model = std::move(model);
    }
    rebuild_client();
}

void ModelService::configure_from_env() {
    configure(env_or("NAR_BASE_URL", kDefaultBaseUrl),
              env_or("NAR_API_KEY", ""),
              env_or("NAR_MODEL", kDefaultModel));
}

bool ModelService::has_api_key() const noexcept {
    return !impl_->api_key.empty();
}

const std::string& ModelService::base_url() const noexcept {
    return impl_->base_url;
}

const std::string& ModelService::api_key() const noexcept {
    return impl_->api_key;
}

const std::string& ModelService::model() const noexcept {
    return impl_->model;
}

ModelClient& ModelService::client() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->client == nullptr) {
        rebuild_client();
    }
    return *impl_->client;
}

}  // namespace agent
