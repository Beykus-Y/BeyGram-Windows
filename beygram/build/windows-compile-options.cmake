# The upstream common options use unbounded /MP. In hosted Windows CI, this
# multiplied MSBuild workers and exhausted commit memory loading Telegram PCHs
# (C3859 / 1455). Bound CL, and allow the memory-heavy Telegram target to
# opt into a single compiler with a forced textual stdafx include.
option(BEYGRAM_LIMIT_MSVC_PROCESSES "Use the bounded Windows MSVC build profile" OFF)
if (MSVC AND BEYGRAM_LIMIT_MSVC_PROCESSES)
    get_target_property(beygram_common_flags common_options INTERFACE_COMPILE_OPTIONS)
    list(FILTER beygram_common_flags EXCLUDE REGEX "^/MP[0-9]*$")
    list(APPEND beygram_common_flags "$<$<NOT:$<BOOL:$<TARGET_PROPERTY:BEYGRAM_MSVC_SERIAL>>>:/MP2>")
    set_property(TARGET common_options PROPERTY INTERFACE_COMPILE_OPTIONS "${beygram_common_flags}")
    unset(beygram_common_flags)
endif ()

function(beygram_target_pch target header)
    if (MSVC AND BEYGRAM_LIMIT_MSVC_PROCESSES)
        # Even with two CL workers, the full Telegram project exhausted its
        # heap (C1060) before losing the PCH mapping (C3859). This target gets
        # a single compiler. Keep the same include order without a .pch file.
        set_property(TARGET ${target} PROPERTY BEYGRAM_MSVC_SERIAL ON)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/FI${header}>")
    else ()
        target_precompile_headers(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:${header}>")
    endif ()
endfunction()
