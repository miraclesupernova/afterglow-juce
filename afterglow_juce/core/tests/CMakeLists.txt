# Unit tests for afterglow-core, using Catch2 v3 fetched at configure time.
include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    # v3.8.1, pinned by commit so a moved tag cannot change what we build.
    GIT_TAG 2b60af89e23d28eefc081bc930831ee9d45ea58b
)
FetchContent_MakeAvailable(Catch2)

add_executable(afterglow_core_tests
    serial_test.cpp
    license_state_test.cpp
    session_test.cpp
    clock_guard_test.cpp
    token_test.cpp
    base64url_test.cpp
    claims_json_test.cpp
    fingerprint_test.cpp
    device_ids_test.cpp
    offline_file_test.cpp
    license_cache_test.cpp
    json_test.cpp
    api_client_test.cpp
    api_limits_test.cpp
    download_test.cpp
    download_link_test.cpp
    schedule_test.cpp
    licensing_test.cpp
    licensing_formats_test.cpp
    licensing_file_trouble_test.cpp
    licensing_newer_file_test.cpp
    licensing_shared_file_test.cpp
    licensing_deactivate_test.cpp
    licensing_trial_test.cpp
    licensing_waits_test.cpp
    licensing_slow_clock_test.cpp
    licensing_floating_test.cpp
    licensing_offline_test.cpp
    licensing_clock_test.cpp
    licensing_clock_guard_test.cpp
    licensing_long_token_test.cpp
    licensing_account_test.cpp
    licensing_crossing_test.cpp
    licensing_crossing_trial_test.cpp
    licensing_migration_test.cpp
    licensing_recheck_test.cpp
    licensing_renewal_test.cpp
    licensing_service_test.cpp
    licensing_unserved_test.cpp
    parser_fuzz_test.cpp
    updates_test.cpp
    coverage_test.cpp
    request_id_test.cpp
    feedback_test.cpp
    device_identity_test.cpp
    content_test.cpp
    macro_names_test.cpp
)
# Every public header, for macro_names_test.cpp: a new one is in it without being added here.
set(public_headers "")
foreach(headers ${CMAKE_CURRENT_SOURCE_DIR}/../include
                ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/include)
    file(GLOB_RECURSE found CONFIGURE_DEPENDS RELATIVE ${headers} ${headers}/*.hpp)
    foreach(header ${found})
        string(APPEND public_headers "#include <${header}>\n")
    endforeach()
endforeach()
file(CONFIGURE OUTPUT afterglow_public_headers.inc CONTENT "${public_headers}" @ONLY)
target_include_directories(afterglow_core_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/include)
# The fake API and ports, shared with the afterglow_juce tests.
add_library(afterglow_test_fakes STATIC fake_api.cpp fake_api_gate.cpp fake_api_grants.cpp
    fake_api_seats.cpp fake_api_tokens.cpp fake_api_content.cpp)
target_include_directories(afterglow_test_fakes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
# Headers only: each test binary links the core and Monocypher its own way (the libraries
# here, the afterglow_juce module in its tests), and two copies would not link.
target_link_libraries(afterglow_test_fakes PUBLIC afterglow::core_headers
    PRIVATE afterglow::monocypher_headers afterglow::warnings)
target_link_libraries(afterglow_core_tests PRIVATE afterglow_test_fakes)
target_include_directories(afterglow_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
# The fake API signs tokens, so the tests link Monocypher themselves.
target_link_libraries(afterglow_core_tests PRIVATE afterglow::core afterglow::monocypher afterglow::warnings
    Catch2::Catch2WithMain)
target_compile_definitions(afterglow_core_tests PRIVATE
    AFTERGLOW_VECTORS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../vectors"
    AFTERGLOW_MODULE_HEADER="${CMAKE_CURRENT_SOURCE_DIR}/../../afterglow_juce.h"
    AFTERGLOW_ROOT_CMAKE="${CMAKE_CURRENT_SOURCE_DIR}/../../../CMakeLists.txt")

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(afterglow_core_tests PROPERTIES TIMEOUT 60)
