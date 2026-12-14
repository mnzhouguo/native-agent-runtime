add_library(agent_core
    core/context.cpp
    core/agent.cpp
    core/agent_loop.cpp
    core/session.cpp
    core/log_sink.cpp
    core/system_prompt.cpp
    core/transcript.cpp
    core/compaction.cpp
    tools/tool_registry.cpp
    tools/tool_executor.cpp
    tools/mcp_gateway.cpp
    tools/bash_tool.cpp
    runtime/process_runner.cpp
    runtime/output_handler.cpp
)

add_library(agent::core ALIAS agent_core)
target_link_libraries(agent_core PRIVATE ${CMAKE_DL_LIBS})

target_include_directories(agent_core
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    SYSTEM PRIVATE
        ${PROJECT_SOURCE_DIR}/third_party
)

if(MSVC)
    target_compile_definitions(agent_core PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

nar_set_warnings(agent_core)
nar_enable_sanitizers(agent_core)

add_library(agent_transport_curl
    transport/curl/http_client.cpp
)

add_library(agent::transport_curl ALIAS agent_transport_curl)

target_include_directories(agent_transport_curl
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(agent_transport_curl
    PUBLIC
        agent_core
        CURL::libcurl
)

nar_set_warnings(agent_transport_curl)
nar_enable_sanitizers(agent_transport_curl)

add_library(agent_provider_openai
    provider/openai/openai_client.cpp
    provider/openai/request.cpp
    provider/openai/response.cpp
    provider/openai/model_service.cpp
)

add_library(agent::provider_openai ALIAS agent_provider_openai)

target_include_directories(agent_provider_openai
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    SYSTEM PRIVATE
        ${PROJECT_SOURCE_DIR}/third_party
)

target_link_libraries(agent_provider_openai
    PUBLIC
        agent_core
        agent_transport_curl
)

nar_set_warnings(agent_provider_openai)
nar_enable_sanitizers(agent_provider_openai)

add_library(agent_runtime SHARED
    ffi/nar_c_api.cpp
)

add_library(agent::runtime ALIAS agent_runtime)
nar_deploy_prompts(agent_runtime)

target_include_directories(agent_runtime
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_definitions(agent_runtime
    PRIVATE
        NAR_BUILD_SHARED
    INTERFACE
        NAR_USE_SHARED
)

target_link_libraries(agent_runtime
    PUBLIC
        agent_core
        agent_provider_openai
        agent_transport_curl
)

if(MSVC)
    target_compile_options(agent_runtime PRIVATE /utf-8)
endif()

nar_set_warnings(agent_runtime)
nar_enable_sanitizers(agent_runtime)

add_executable(agent_example
    ${PROJECT_SOURCE_DIR}/examples/basic/main.cpp
)

target_link_libraries(agent_example
    PRIVATE
        agent_core
        agent_provider_openai
        agent_transport_curl
)

if(MSVC)
    target_compile_definitions(agent_example PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(agent_example PRIVATE /utf-8)
endif()

nar_set_warnings(agent_example)
nar_enable_sanitizers(agent_example)
