# afterglow-core: pure C++17 licensing logic with no JUCE dependency.
add_library(afterglow_core STATIC
    src/serial.cpp
    src/license_state.cpp
    src/session.cpp
    src/clock_guard.cpp
    src/base64url.cpp
    src/claims_json.cpp
    src/token.cpp
    src/trial.cpp
    src/fingerprint.cpp
    src/offline_file.cpp
    src/license_cache.cpp
    src/json.cpp
    src/api_client.cpp
    src/api_grant.cpp
    src/api_updates.cpp
    src/api_download.cpp
    src/feedback.cpp
    src/download.cpp
    src/sha256.cpp
    src/content.cpp
    src/schedule.cpp
    src/licensing.cpp
    src/licensing_account.cpp
    src/licensing_device.cpp
    src/licensing_updates.cpp
    src/licensing_events.cpp
    src/licensing_file.cpp
    src/licensing_save.cpp
    src/licensing_seat.cpp
    src/licensing_time.cpp
    src/licensing_offline.cpp
    src/coverage.cpp
)
add_library(afterglow::core ALIAS afterglow_core)
# The headers alone, for code that is linked with the core some other way: the test fakes, and
# anything built into a plugin whose afterglow_juce module compiles the core.
add_library(afterglow_core_headers INTERFACE)
add_library(afterglow::core_headers ALIAS afterglow_core_headers)
target_include_directories(afterglow_core_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(afterglow_core_headers INTERFACE cxx_std_17)
target_link_libraries(afterglow_core PUBLIC afterglow::core_headers
    PRIVATE afterglow::warnings afterglow::monocypher)
# Plugins are shared libraries: the static core must be position-independent. Hidden
# visibility keeps two vendors' plugins (on different SDK versions) in one DAW process from
# interposing each other's afterglow:: symbols.
set_target_properties(afterglow_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
