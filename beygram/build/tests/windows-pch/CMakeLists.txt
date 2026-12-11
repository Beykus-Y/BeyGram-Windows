cmake_minimum_required(VERSION 3.25)
project(BeyGramHostedPch LANGUAGES CXX)
if (NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Run with an x64 MSVC toolchain")
endif ()
get_filename_component(beygram_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
add_library(common_options INTERFACE)
# This tiny fixture exercises compiler options, not DirectX runtime helpers.
add_library(windows_pch_no_directx_helper INTERFACE)
add_library(desktop-app::win_directx_helper ALIAS windows_pch_no_directx_helper)
include("${beygram_root}/cmake/options_win.cmake")
get_target_property(upstream_flags common_options INTERFACE_COMPILE_OPTIONS)
if (NOT "/MP" IN_LIST upstream_flags)
    message(FATAL_ERROR "Upstream compiler flags changed; re-evaluate the override")
endif ()
set(BEYGRAM_LIMIT_MSVC_PROCESSES ON)
include("${beygram_root}/beygram/build/windows-compile-options.cmake")

# Neither source includes the fixture PCH itself: builds must inject it in
# both modes. Keep one PCH-using target alongside the low-memory target to
# detect accidental project-wide disabling.
set(fixture_header "${CMAKE_CURRENT_BINARY_DIR}/fixture-pch.h")
file(WRITE "${fixture_header}" "#pragma once\n#include <vector>\ninline int marker() { return std::vector<int>{7}.front(); }\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/main.cpp" "int main() { return marker() == 7 ? 0 : 1; }\n")
add_executable(windows-pch "${CMAKE_CURRENT_BINARY_DIR}/main.cpp")
target_link_libraries(windows-pch PRIVATE common_options)
beygram_target_pch(windows-pch "${fixture_header}")

set(BEYGRAM_LIMIT_MSVC_PROCESSES OFF)
add_executable(windows-pch-default "${CMAKE_CURRENT_BINARY_DIR}/main.cpp")
target_link_libraries(windows-pch-default PRIVATE common_options)
beygram_target_pch(windows-pch-default "${fixture_header}")
