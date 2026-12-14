cmake_minimum_required(VERSION 3.16)

project(native-agent-runtime
    VERSION 0.2.0
    DESCRIPTION "Native agent runtime"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NAR_BUILD_TESTS "Build unit tests" ON)
option(NAR_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(NAR_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(NAR_ENABLE_TSAN "Enable ThreadSanitizer" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Sanitizers)
include(Dependencies)

function(nar_deploy_prompts target)
    foreach(prompt default summary-system summary-format)
        file(GENERATE OUTPUT "$<TARGET_FILE_DIR:${target}>/prompts/${prompt}.txt"
            INPUT "${PROJECT_SOURCE_DIR}/prompts/${prompt}.txt")
    endforeach()
endfunction()

add_subdirectory(src)

if(NAR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
