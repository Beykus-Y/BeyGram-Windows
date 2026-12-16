# No key or identity in the ordinary build: do not contact GitHub or apply an update.
set(BEYGRAM_OTA_BUILD "0" CACHE STRING "Signed BeyGram Windows OTA build number")
set(BEYGRAM_OTA_CHANNEL "" CACHE STRING "Signed BeyGram Windows OTA channel (currently dev only)")
set(BEYGRAM_OTA_VERSION "" CACHE STRING "BeyGram version (four numeric components)")
set(BEYGRAM_OTA_PUBLIC_KEY_FILE "" CACHE FILEPATH "Trusted RSA SPKI public PEM")
set(beygram_ota_public_key "")

if(NOT BEYGRAM_OTA_BUILD STREQUAL "0"
    OR NOT BEYGRAM_OTA_CHANNEL STREQUAL ""
    OR NOT BEYGRAM_OTA_VERSION STREQUAL ""
    OR NOT BEYGRAM_OTA_PUBLIC_KEY_FILE STREQUAL "")
    if(NOT WIN32 OR NOT DESKTOP_APP_DISABLE_AUTOUPDATE OR build_winstore)
        message(FATAL_ERROR "BeyGram OTA requires Windows desktop and the Telegram updater disabled")
    endif()
    string(LENGTH "${BEYGRAM_OTA_BUILD}" beygram_ota_build_length)
    if(NOT BEYGRAM_OTA_BUILD MATCHES "^[1-9][0-9]*$"
        OR beygram_ota_build_length GREATER 10
        OR NOT BEYGRAM_OTA_CHANNEL STREQUAL "dev"
        OR NOT BEYGRAM_OTA_VERSION MATCHES "^[0-9]+[.][0-9]+[.][0-9]+[.][0-9]+$"
        OR NOT EXISTS "${BEYGRAM_OTA_PUBLIC_KEY_FILE}")
        message(FATAL_ERROR "BeyGram OTA requires a complete build/channel/version and an owner public key")
    endif()
    file(READ "${BEYGRAM_OTA_PUBLIC_KEY_FILE}" beygram_ota_public_key LIMIT 4097)
    string(REPLACE "\r" "" beygram_ota_public_key "${beygram_ota_public_key}")
    string(STRIP "${beygram_ota_public_key}" beygram_ota_public_key)
    string(LENGTH "${beygram_ota_public_key}" beygram_ota_public_key_length)
    if(beygram_ota_public_key_length GREATER 4096
        OR NOT beygram_ota_public_key MATCHES "^-----BEGIN PUBLIC KEY-----\n[A-Za-z0-9+/=\n]+\n-----END PUBLIC KEY-----$")
        message(FATAL_ERROR "BeyGram OTA public key must be a single SPKI PEM")
    endif()
endif()

# The Windows standalone toolkit links Qt6Network.lib directly instead of
# the Qt::Network target, so Qt's private Windows DNSAPI link is not inherited.
set(beygram_ota_dns_import_library dnsapi)

if(WIN32 AND NOT build_winstore)
    target_link_libraries(Telegram PRIVATE ${beygram_ota_dns_import_library})
    configure_file(
        "${src_loc}/core/beygram_ota_config.h.in"
        "${CMAKE_CURRENT_BINARY_DIR}/beygram_ota_config.h"
        @ONLY)
    target_include_directories(Telegram PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_sources(Telegram PRIVATE
        "${src_loc}/core/beygram_ota_archive_win.cpp"
        "${src_loc}/core/beygram_ota_contract.cpp"
        "${src_loc}/core/beygram_ota_win.cpp")
    target_compile_definitions(Telegram PRIVATE BEYGRAM_DESKTOP_OTA_AVAILABLE=1)
endif()

if(DESKTOP_APP_TEST_APPS OR TDESKTOP_BUILD_UPDATE_TESTS)
    add_executable(test_beygram_ota_contract)
    init_target(test_beygram_ota_contract "(tests)")
    target_include_directories(test_beygram_ota_contract PRIVATE "${src_loc}")
    target_sources(test_beygram_ota_contract PRIVATE
        "${src_loc}/core/beygram_ota_contract.cpp"
        "${src_loc}/tests/test_beygram_ota_contract.cpp")
    target_link_libraries(test_beygram_ota_contract PRIVATE
        desktop-app::external_qt desktop-app::external_openssl)
    if(WIN32 AND DESKTOP_APP_WIN7_BASELINE)
        target_link_libraries(test_beygram_ota_contract PRIVATE desktop-app::lib_base)
    endif()
    set_target_properties(test_beygram_ota_contract PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

if(WIN32 AND (DESKTOP_APP_TEST_APPS OR TDESKTOP_BUILD_UPDATE_TESTS))
    add_executable(test_beygram_ota_archive)
    init_target(test_beygram_ota_archive "(tests)")
    target_include_directories(test_beygram_ota_archive PRIVATE "${src_loc}")
    target_sources(test_beygram_ota_archive PRIVATE
        "${src_loc}/core/beygram_ota_archive_win.cpp"
        "${src_loc}/tests/test_beygram_ota_archive_win.cpp")
    target_link_libraries(test_beygram_ota_archive PRIVATE
        desktop-app::external_qt desktop-app::external_minizip)
    if(DESKTOP_APP_WIN7_BASELINE)
        target_link_libraries(test_beygram_ota_archive PRIVATE desktop-app::lib_base)
    endif()
    set_target_properties(test_beygram_ota_archive PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

if(WIN32 AND TDESKTOP_BUILD_UPDATE_TESTS AND NOT build_winstore)
    foreach(dns_probe IN ITEMS beygram_ota_dns_link_baseline beygram_ota_dns_link_fixed)
        add_executable(${dns_probe} EXCLUDE_FROM_ALL
            "${src_loc}/tests/test_beygram_ota_qt_dns_link_win.cpp")
        init_target(${dns_probe} "(tests)")
        target_link_libraries(${dns_probe} PRIVATE desktop-app::external_qt)
        if(DESKTOP_APP_WIN7_BASELINE)
            target_link_libraries(${dns_probe} PRIVATE desktop-app::lib_base)
        endif()
        set_target_properties(${dns_probe} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    endforeach()
    target_link_libraries(beygram_ota_dns_link_fixed PRIVATE ${beygram_ota_dns_import_library})
endif()

# Isolated Windows source-to-object portability pilot, not an app build.
option(BEYGRAM_OTA_RELOCATION_PROBE "Build the no-credentials Windows OTA object pilot" OFF)
set(BEYGRAM_OTA_RELOCATION_OBJECT "" CACHE FILEPATH "Exact key-free object from another CI runner")
if(WIN32 AND TDESKTOP_BUILD_UPDATE_TESTS AND BEYGRAM_OTA_RELOCATION_PROBE AND NOT build_winstore)
    add_library(beygram_ota_relocation_donor OBJECT EXCLUDE_FROM_ALL
        "${src_loc}/core/beygram_ota_contract.cpp")
    init_target(beygram_ota_relocation_donor "(tests)")
    target_include_directories(beygram_ota_relocation_donor PRIVATE "${src_loc}")
    target_link_libraries(beygram_ota_relocation_donor PRIVATE desktop-app::external_qt desktop-app::external_openssl)

    if(BEYGRAM_OTA_RELOCATION_OBJECT)
        if(NOT IS_ABSOLUTE "${BEYGRAM_OTA_RELOCATION_OBJECT}" OR
            NOT EXISTS "${BEYGRAM_OTA_RELOCATION_OBJECT}")
            message(FATAL_ERROR "The hosted relocation pilot requires a verified donor object")
        endif()
        set_source_files_properties("${BEYGRAM_OTA_RELOCATION_OBJECT}" PROPERTIES EXTERNAL_OBJECT TRUE)
        add_executable(beygram_ota_relocation_link EXCLUDE_FROM_ALL
            "${src_loc}/tests/test_beygram_ota_relocation_win.cpp"
            "${BEYGRAM_OTA_RELOCATION_OBJECT}")
        init_target(beygram_ota_relocation_link "(tests)")
        target_include_directories(beygram_ota_relocation_link PRIVATE "${src_loc}" "${CMAKE_CURRENT_BINARY_DIR}")
        target_link_libraries(beygram_ota_relocation_link PRIVATE desktop-app::external_qt desktop-app::external_openssl)
        if(DESKTOP_APP_WIN7_BASELINE)
            target_link_libraries(beygram_ota_relocation_link PRIVATE desktop-app::lib_base)
        endif()
        set_target_properties(beygram_ota_relocation_link PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    endif()
endif()

# Generate a no-PDB comparison profile only for the disposable OTA canary.
# Never enable it in the packaged/credentialed build or change shared options.
option(BEYGRAM_OTA_RELINK_PROFILE_PROBE "Generate the Windows OTA relink comparison profile" OFF)
if(BEYGRAM_OTA_RELINK_PROFILE_PROBE)
    if(NOT WIN32 OR NOT MSVC OR build_winstore OR NOT DESKTOP_APP_DISABLE_AUTOUPDATE
        OR NOT TDESKTOP_API_TEST OR NOT TDESKTOP_BUILD_UPDATE_TESTS
        OR NOT "$ENV{GITHUB_ACTIONS}" STREQUAL "true"
        OR NOT "$ENV{GITHUB_EVENT_NAME}" STREQUAL "pull_request"
        OR NOT "$ENV{GITHUB_REPOSITORY}" STREQUAL "Beykus-Y/BeyGram-Windows"
        OR NOT BEYGRAM_OTA_BUILD MATCHES "^4[23]$")
        message(FATAL_ERROR "The relink comparison profile requires the disposable test-only OTA fixture")
    endif()
    if(NOT "$ENV{GITHUB_JOB}" STREQUAL "ota-acceptance"
        AND NOT ("$ENV{GITHUB_JOB}" STREQUAL "ota-relocation-receiver"
            AND BEYGRAM_OTA_RELOCATION_PROBE AND BEYGRAM_OTA_RELOCATION_OBJECT))
        message(FATAL_ERROR "The relink comparison profile is unavailable in this CI job")
    endif()
    # The pinned common options choose /DEBUG:NONE for an empty format.
    # Preserve /OPT:REF and the previous /DEBUG default of NOICF explicitly.
    get_target_property(ota_previous_debug_format Telegram MSVC_DEBUG_INFORMATION_FORMAT)
    if(NOT ota_previous_debug_format)
        message(FATAL_ERROR "The relink comparison profile requires the pinned default debug format")
    endif()
    # Restrict the changed debug mode to Release. The generated Visual Studio
    # project includes Debug and other configurations that must not change.
    set_property(TARGET Telegram PROPERTY MSVC_DEBUG_INFORMATION_FORMAT
        "$<$<NOT:$<CONFIG:Release>>:${ota_previous_debug_format}>")
    target_link_options(Telegram PRIVATE "$<$<CONFIG:Release>:/OPT:NOICF>")
endif()
