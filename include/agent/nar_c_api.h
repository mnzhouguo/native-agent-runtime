#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(NAR_BUILD_SHARED)
#define NAR_API __declspec(dllexport)
#elif defined(NAR_USE_SHARED)
#define NAR_API __declspec(dllimport)
#else
#define NAR_API
#endif
#else
#define NAR_API __attribute__((visibility("default")))
#endif

typedef struct NarAgent NarAgent;

NAR_API NarAgent* nar_agent_create(const char* base_url, const char* api_key, const char* model);
NAR_API const char* nar_agent_run(NarAgent* agent, const char* user_input);
NAR_API const char* nar_agent_last_error(NarAgent* agent);
NAR_API void nar_agent_destroy(NarAgent* agent);

#ifdef __cplusplus
}
#endif