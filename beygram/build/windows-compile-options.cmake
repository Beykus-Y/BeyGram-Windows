# The upstream common options use unbounded /MP. In hosted Windows CI, this
# multiplied MSBuild workers and exhausted commit memory loading Telegram PCHs
# (C3859 / 1455). Bound CL, and allow the memory-heavy Telegram target to
# opt into a single compiler without losing PCH reuse.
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
        # One CL for this large target. PCH is retained now that the compile
        # gets a fresh runner and a full six-hour slot, without nested /MP.
        set_property(TARGET ${target} PROPERTY BEYGRAM_MSVC_SERIAL ON)
    endif ()
    target_precompile_headers(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:${header}>")
endfunction()
