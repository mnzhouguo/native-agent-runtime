add_library(native_agent_runtime
    version.cpp
)

add_library(nar::runtime ALIAS native_agent_runtime)

target_include_directories(native_agent_runtime
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

nar_set_warnings(native_agent_runtime)
nar_enable_sanitizers(native_agent_runtime)

add_executable(native-agent-runtime
    main.cpp
)

target_link_libraries(native-agent-runtime
    PRIVATE
        native_agent_runtime
)

nar_set_warnings(native-agent-runtime)
nar_enable_sanitizers(native-agent-runtime)
