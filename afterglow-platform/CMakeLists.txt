# afterglow-platform: the core's ports on the operating system (storage, lock, machine ID,
# the licence folder), with no JUCE, so the adapters are tested by ctest like the core.
# Adapters exist for macOS and Linux.
if(NOT (APPLE OR UNIX))
    message(STATUS "afterglow-platform: skipped, no adapters for ${CMAKE_SYSTEM_NAME}")
    return()
endif()

set(platform_sources src/paths_posix.cpp src/posix_io.cpp src/file_storage_posix.cpp src/file_lock_posix.cpp
    src/system_posix.cpp)
if(APPLE)
    list(APPEND platform_sources src/machine_id_mac.cpp)
else()
    list(APPEND platform_sources src/machine_id_linux.cpp)
endif()

add_library(afterglow_platform STATIC ${platform_sources})
add_library(afterglow::platform ALIAS afterglow_platform)
target_include_directories(afterglow_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(afterglow_platform PUBLIC afterglow::core PRIVATE afterglow::warnings)
if(APPLE)
    target_link_libraries(afterglow_platform PRIVATE "-framework IOKit" "-framework CoreFoundation")
endif()
set_target_properties(afterglow_platform PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

if(AFTERGLOW_BUILD_TESTS)
    add_executable(afterglow_platform_tests
        tests/paths_test.cpp
        tests/file_storage_test.cpp
        tests/file_lock_test.cpp
        tests/machine_id_test.cpp
        tests/system_test.cpp)
    target_link_libraries(afterglow_platform_tests PRIVATE afterglow::platform afterglow::warnings Catch2::Catch2WithMain)
    include(FetchContent)
    FetchContent_GetProperties(Catch2) # fetched by afterglow-core/tests
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(afterglow_platform_tests PROPERTIES TIMEOUT 60)
endif()
