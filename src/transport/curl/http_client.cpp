#include "agent/curl_http_transport.h"

#include <curl/curl.h>

#include <mutex>
#include <utility>

namespace agent {
namespace {

void ensure_curl_initialized() {
    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

size_t append_body(char* ptr, size_t size, size_t nmemb, void* userdata) {
    const size_t bytes = size * nmemb;
    static_cast<std::string*>(userdata)->append(ptr, bytes);
    return bytes;
}

}  // namespace

CurlHttpTransport::CurlHttpTransport() {
    ensure_curl_initialized();
}

CurlHttpTransport::~CurlHttpTransport() = default;

Result<HttpResponse> CurlHttpTransport::post_json(
    const std::string& url,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::string& body,
    long timeout_seconds) {
    CURL* curl = curl_easy_init();
    if (curl == nullptr) {
        return Result<HttpResponse>::err("curl_easy_init failed");
    }

    std::string response_body;
    curl_slist* curl_headers = nullptr;
    for (const auto& [key, value] : headers) {
        const std::string line = key + ": " + value;
        curl_headers = curl_slist_append(curl_headers, line.c_str());
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, curl_headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response_body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout_seconds);

    const CURLcode rc = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

    curl_slist_free_all(curl_headers);
    curl_easy_cleanup(curl);

    if (rc != CURLE_OK) {
        return Result<HttpResponse>::err(curl_easy_strerror(rc));
    }

    return Result<HttpResponse>::ok(HttpResponse{status, std::move(response_body)});
}

}  // namespace agent
