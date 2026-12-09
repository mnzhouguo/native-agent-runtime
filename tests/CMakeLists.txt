include(FetchContent)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(googletest)

add_executable(nar_tests
    version_test.cpp
)

target_link_libraries(nar_tests
    PRIVATE
        native_agent_runtime
        GTest::gtest_main
)

nar_set_warnings(nar_tests)
nar_enable_sanitizers(nar_tests)

include(GoogleTest)
gtest_discover_tests(nar_tests)
