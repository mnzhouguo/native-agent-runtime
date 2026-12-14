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
/// Synchronous notification on the run thread: 1 before a Bash call, 0 on return.
typedef void (*NarToolActivityCallback)(int active);
NAR_API void nar_agent_set_tool_activity_callback(NarAgent* agent, NarToolActivityCallback callback);

/// Create agent using global ModelService config and NAR_SYSTEM_PROMPT from the environment and bash workspace (may be empty).
NAR_API NarAgent* nar_agent_create(const char* workspace);

/// Optional: override global ModelService, then create agent with NAR_SYSTEM_PROMPT for workspace.
NAR_API NarAgent* nar_agent_create_with_endpoint(const char* base_url,
                                                 const char* api_key,
                                                 const char* model,
                                                 const char* workspace);

/// Creates an agent using the caller's nonempty UTF-8 system prompt.
NAR_API NarAgent* nar_agent_create_with_prompt(const char* base_url, const char* api_key,
                                              const char* model, const char* workspace,
                                              const char* system_prompt);

/// Open or restore one conversation in its caller-owned exclusive directory.
NAR_API NarAgent* nar_agent_open_session(const char* base_url, const char* api_key, const char* model,
                                         const char* workspace, const char* system_prompt, const char* session_dir);

/// Refresh tools exposed by this agent's cloud gateway before each turn (1 on success).
NAR_API int nar_agent_configure_mcp(NarAgent* agent, const char* gateway_url,
                                    const char* workspace_id, const char* agent_id);

/// Run one turn; returns final assistant text or nullptr on error.
NAR_API const char* nar_agent_run(NarAgent* agent, const char* user_input);

/// JSON array of tool steps from the last successful/failed run:
/// [{"name":"...","arguments":"...","content":"...","isError":false}]
NAR_API const char* nar_agent_last_trace(NarAgent* agent);

NAR_API const char* nar_agent_last_error(NarAgent* agent);
/// User-facing UTF-8 description. The returned literal has static lifetime.
NAR_API const char* nar_user_error_message(const char* diagnostic);
NAR_API void nar_agent_destroy(NarAgent* agent);

#ifdef __cplusplus
}
#endif
