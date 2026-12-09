#include "agent/nar_c_api.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

namespace {

std::string require_env(const char* name) {
    const char* value = std::getenv(name);
    EXPECT_TRUE(value != nullptr && value[0] != '\0') << name << " is required";
    return value == nullptr ? std::string{} : value;
}

std::string env_or(const char* name, const char* fallback) {
    const char* value = std::getenv(name);
    return (value == nullptr || value[0] == '\0') ? fallback : value;
}

}  // namespace

TEST(NarCApiTest, CanCreateRunAndDestroyThroughSharedAbi) {
    const std::string api_key = require_env("NAR_API_KEY");
    if (api_key.empty()) {
        return;
    }

    NarAgent* agent = nar_agent_create(
        env_or("NAR_BASE_URL", "https://llm.talkweb.com.cn/v1").c_str(),
        api_key.c_str(),
        env_or("NAR_MODEL", "glm-5.3-flash").c_str());
    ASSERT_NE(agent, nullptr);

    const char* reply = nar_agent_run(agent, "Reply with exactly: PONG");
    ASSERT_NE(reply, nullptr) << nar_agent_last_error(agent);
    EXPECT_NE(std::string(reply).find("PONG"), std::string::npos) << reply;

    nar_agent_destroy(agent);
}
