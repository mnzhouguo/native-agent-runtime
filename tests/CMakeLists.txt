include(FetchContent)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

set(_nar_gtest_zip "${CMAKE_SOURCE_DIR}/third_party/googletest-1.15.2.zip")
if(EXISTS "${_nar_gtest_zip}")
    set(_nar_gtest_url "${_nar_gtest_zip}")
else()
    set(_nar_gtest_url "https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip")
endif()

FetchContent_Declare(
    googletest
    URL "${_nar_gtest_url}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(googletest)

add_executable(agent_tests
    unit/core/message_context_test.cpp
    unit/core/agent_loop_test.cpp
    unit/core/session_event_test.cpp
    unit/tools/tool_system_test.cpp
    unit/bash_tool_test.cpp
    unit/provider/openai_protocol_test.cpp
    integration/live_agent_test.cpp
    integration/bash_agent_test.cpp
    integration/c_api_test.cpp
    acceptance/markdown_editing_test.cpp
    acceptance/session_turn_bash_acceptance_test.cpp
    acceptance/compaction_image_acceptance_test.cpp
    acceptance/mcp_gateway_acceptance_test.cpp
)

nar_deploy_prompts(agent_tests)

target_link_libraries(agent_tests
    PRIVATE
        agent_core
        agent_provider_openai
        agent_transport_curl
        agent_runtime
        GTest::gtest_main
)

# Windows: ensure agent_runtime.dll is next to the test executable.
add_custom_command(TARGET agent_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:agent_runtime>
        $<TARGET_FILE_DIR:agent_tests>
)

target_include_directories(agent_tests
    PRIVATE
        ${PROJECT_SOURCE_DIR}/tests
    SYSTEM PRIVATE
        ${PROJECT_SOURCE_DIR}/third_party
)

target_compile_definitions(agent_tests
    PRIVATE
        NAR_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

if(MSVC)
    target_compile_definitions(agent_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(agent_tests PRIVATE /utf-8)
endif()

nar_set_warnings(agent_tests)
nar_enable_sanitizers(agent_tests)

include(GoogleTest)
gtest_discover_tests(agent_tests)
