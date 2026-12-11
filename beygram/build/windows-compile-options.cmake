# The upstream common options use unbounded /MP. In hosted Windows CI, this
# multiplied MSBuild workers and exhausted commit memory loading Telegram PCHs
# (C3859 / 1455). Bound CL while retaining the precompiled headers.
option(BEYGRAM_LIMIT_MSVC_PROCESSES "Bound MSVC workers on hosted CI" OFF)
if (MSVC AND BEYGRAM_LIMIT_MSVC_PROCESSES)
    get_target_property(beygram_common_flags common_options INTERFACE_COMPILE_OPTIONS)
    list(FILTER beygram_common_flags EXCLUDE REGEX "^/MP[0-9]*$")
    list(APPEND beygram_common_flags /MP2)
    set_property(TARGET common_options PROPERTY INTERFACE_COMPILE_OPTIONS "${beygram_common_flags}")
    unset(beygram_common_flags)
endif ()
