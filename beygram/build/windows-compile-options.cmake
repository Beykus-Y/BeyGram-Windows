# Keep application/project concurrency bounded on hosted Windows. Even with
# one MSBuild project and a single CL, Telegram exhausted compiler heap while
# using its full PCH. Keep the same forced header but don't map a shared PCH
# for that target. Two fresh CL workers recover build throughput.
option(BEYGRAM_LIMIT_MSVC_PROCESSES "Use the bounded Windows MSVC build profile" OFF)
if (MSVC AND BEYGRAM_LIMIT_MSVC_PROCESSES)
    get_target_property(beygram_common_flags common_options INTERFACE_COMPILE_OPTIONS)
    list(FILTER beygram_common_flags EXCLUDE REGEX "^/MP[0-9]*$")
    list(APPEND beygram_common_flags /MP2)
    set_property(TARGET common_options PROPERTY INTERFACE_COMPILE_OPTIONS "${beygram_common_flags}")
    unset(beygram_common_flags)
endif ()


function(beygram_target_pch target header)
    if (MSVC AND BEYGRAM_LIMIT_MSVC_PROCESSES)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/FI${header}>")
    else ()
        target_precompile_headers(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:${header}>")
    endif ()
endfunction()
