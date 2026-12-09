function(nar_enable_sanitizers target)
    if(MSVC)
        if(NAR_ENABLE_ASAN OR NAR_ENABLE_UBSAN OR NAR_ENABLE_TSAN)
            message(WARNING "Sanitizers are not configured for MSVC in this project.")
        endif()
        return()
    endif()

    set(flags "")

    if(NAR_ENABLE_ASAN)
        list(APPEND flags -fsanitize=address -fno-omit-frame-pointer)
    endif()

    if(NAR_ENABLE_UBSAN)
        list(APPEND flags -fsanitize=undefined -fno-omit-frame-pointer)
    endif()

    if(NAR_ENABLE_TSAN)
        list(APPEND flags -fsanitize=thread)
    endif()

    if(flags)
        target_compile_options(${target} PRIVATE ${flags})
        target_link_options(${target} PRIVATE ${flags})
    endif()
endfunction()
