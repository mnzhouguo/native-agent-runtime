function(nar_set_warnings target)
    if(MSVC)
        # /utf-8: source and execution charset so Chinese comments/strings compile.
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wshadow
        )
    endif()
endfunction()
