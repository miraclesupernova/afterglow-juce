# afterglow-platform: the core's ports on the operating system (storage, lock, machine ID,
# the licence folder), with no JUCE, so the adapters are tested by ctest like the core.
# Adapters exist for macOS, Linux and Windows.
if(NOT (APPLE OR UNIX OR WIN32))
    message(STATUS "afterglow-platform: skipped, no adapters for ${CMAKE_SYSTEM_NAME}")
    return()
endif()

set(platform_sources src/paths.cpp src/clock.cpp src/replace.cpp src/module_icon.cpp src/closable_thread.cpp)
if(WIN32)
    list(APPEND platform_sources src/paths_windows.cpp src/windows_io.cpp src/file_storage_windows.cpp src/replace_windows.cpp src/new_file_windows.cpp
        src/file_lock_windows.cpp src/machine_id_windows.cpp src/system_windows.cpp src/module_icon_windows.cpp
        src/closable_thread_windows.cpp)
else()
    list(APPEND platform_sources src/paths_posix.cpp src/posix_io.cpp src/file_storage_posix.cpp src/new_file_posix.cpp
        src/file_lock_posix.cpp src/system_posix.cpp src/closable_thread_posix.cpp)
    if(APPLE)
        list(APPEND platform_sources src/machine_id_mac.cpp src/module_icon_mac.cpp)
    else()
        list(APPEND platform_sources src/machine_id_linux.cpp src/desktop_linux.cpp)
    endif()
endif()

add_library(afterglow_platform STATIC ${platform_sources})
add_library(afterglow::platform ALIAS afterglow_platform)
target_include_directories(afterglow_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
find_package(Threads REQUIRED)
target_link_libraries(afterglow_platform PUBLIC afterglow::core Threads::Threads ${CMAKE_DL_LIBS}
    PRIVATE afterglow::warnings)
if(APPLE)
    target_link_libraries(afterglow_platform PRIVATE "-framework IOKit" "-framework CoreFoundation")
elseif(WIN32)
    # A static library passes these on to the plugin that links it: BCryptGenRandom (bcrypt),
    # the registry and the process token (advapi32), GetUserProfileDirectory and
    # ExpandEnvironmentStringsForUser (userenv), and SystemParametersInfoW (user32).
    target_link_libraries(afterglow_platform PRIVATE bcrypt advapi32 userenv user32)
endif()
set_target_properties(afterglow_platform PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

if(AFTERGLOW_BUILD_TESTS AND PROJECT_IS_TOP_LEVEL) # never in a project that adds the SDK
    set(platform_tests
        tests/paths_test.cpp
        tests/file_storage_test.cpp
        tests/replace_test.cpp
        tests/stranded_test.cpp
        tests/file_lock_test.cpp
        tests/machine_id_test.cpp
        tests/system_test.cpp
        tests/new_file_test.cpp
        tests/module_icon_test.cpp
        tests/module_icon_fuzz_test.cpp
        tests/closable_thread_test.cpp)
    if(WIN32)
        # The lock and paths tests start this binary again (to hold the lock in another
        # process, to resolve the licence folder under another environment), so it has its
        # own main.
        list(APPEND platform_tests tests/paths_windows_test.cpp tests/file_storage_windows_test.cpp
            tests/lock_holder_windows.cpp tests/child_windows.cpp tests/main_windows.cpp)
        set(platform_catch Catch2::Catch2 shell32) # CommandLineToArgvW
    else()
        list(APPEND platform_tests tests/paths_posix_test.cpp tests/file_storage_posix_test.cpp
            tests/lock_holder_posix.cpp tests/desktop_linux_test.cpp)
        set(platform_catch Catch2::Catch2WithMain)
    endif()
    add_executable(afterglow_platform_tests ${platform_tests})
    target_link_libraries(afterglow_platform_tests PRIVATE afterglow::platform afterglow::warnings
        ${platform_catch})
    # A binary to load and unload, as a host does a plugin (closable_thread_test.cpp).
    add_library(afterglow_closing_probe MODULE tests/closing_probe.cpp)
    target_link_libraries(afterglow_closing_probe PRIVATE afterglow::platform afterglow::warnings)
    add_dependencies(afterglow_platform_tests afterglow_closing_probe)
    target_compile_definitions(afterglow_platform_tests PRIVATE
        AFTERGLOW_CLOSING_PROBE="$<TARGET_FILE:afterglow_closing_probe>")
    # replace_test.cpp tests the Windows write's portable half (src/replace.hpp) on every system.
    target_include_directories(afterglow_platform_tests PRIVATE src)
    include(FetchContent)
    FetchContent_GetProperties(Catch2) # fetched by afterglow_juce/core/tests
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(afterglow_platform_tests PROPERTIES TIMEOUT 60)
endif()
