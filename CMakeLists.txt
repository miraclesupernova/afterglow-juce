# Afterglow JUCE SDK: top-level build.
#
# afterglow-core and afterglow-platform (no JUCE) always; with AFTERGLOW_BUILD_JUCE, JUCE is
# fetched and the afterglow_juce module's tests and the demo plugin are built too.
cmake_minimum_required(VERSION 3.24)
project(afterglow_sdk VERSION 0.1.0 LANGUAGES C CXX)

# Tests and -Werror default on only when this is the top-level project, so a plugin that
# pulls the SDK in with FetchContent does not build our tests or break on a new warning.
option(AFTERGLOW_BUILD_TESTS "Build afterglow-core unit tests" ${PROJECT_IS_TOP_LEVEL})
option(AFTERGLOW_BUILD_JUCE "Fetch JUCE; build the afterglow_juce tests and the demo plugin" OFF)
option(AFTERGLOW_WARNINGS_AS_ERRORS "Treat warnings as errors in SDK code" ${PROJECT_IS_TOP_LEVEL})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Warnings for code we own. Namespaced so it cannot clash with a consumer's targets.
add_library(afterglow_sdk_warnings INTERFACE)
add_library(afterglow::warnings ALIAS afterglow_sdk_warnings)
if(MSVC)
    target_compile_options(afterglow_sdk_warnings INTERFACE /W4 /permissive- /utf-8
                           $<$<BOOL:${AFTERGLOW_WARNINGS_AS_ERRORS}>:/WX>)
    # The CRT's "secure" replacements (gmtime_s, getenv_s) are not standard C++; the standard
    # calls the tests make would otherwise warn (C4996), and warnings are errors.
    target_compile_definitions(afterglow_sdk_warnings INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(afterglow_sdk_warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow
                           -Wfloat-equal -Woverloaded-virtual
                           $<$<BOOL:${AFTERGLOW_WARNINGS_AS_ERRORS}>:-Werror>)
endif()

add_subdirectory(third_party/monocypher)

add_subdirectory(afterglow-core)

if(AFTERGLOW_BUILD_TESTS)
    enable_testing()
    add_subdirectory(afterglow-core/tests)
endif()

add_subdirectory(afterglow-platform)


if(AFTERGLOW_BUILD_JUCE)
    # JUCE, the afterglow_juce module, its tests and the demo plugin (AFTERGLOW_BUILD_JUCE).
    #
    # JUCE is the 9.0.3 release tarball, pinned by its SHA-256 so a moved tag cannot change what
    # we build. JUCE 9 has no CLAP format; clap-juce-extensions adds it, pinned by commit (it
    # needs its git submodules, so it cannot come as a tarball). To reuse a checkout, set
    # FETCHCONTENT_SOURCE_DIR_JUCE.
    if(APPLE)
        enable_language(OBJCXX)
    endif()
    include(FetchContent)
    FetchContent_Declare(JUCE
        URL https://github.com/juce-framework/JUCE/archive/refs/tags/9.0.3.tar.gz
        URL_HASH SHA256=a81e5508b8a0efa483917794ebeaff56aed3075730c405a947734413f40c1aba)
    FetchContent_Declare(clap_juce_extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG 6bde108329ff9fc24404b79b8b397261a75cf6a8 # 2026-11-06
        GIT_SUBMODULES_RECURSE TRUE)
    FetchContent_MakeAvailable(JUCE clap_juce_extensions)

    juce_add_module(${PROJECT_SOURCE_DIR}/afterglow_juce)
    target_link_libraries(afterglow_juce INTERFACE afterglow::platform)

    if(AFTERGLOW_BUILD_TESTS)
        add_subdirectory(${PROJECT_SOURCE_DIR}/afterglow_juce/tests ${CMAKE_BINARY_DIR}/afterglow_juce_tests)
    endif()
    add_subdirectory(${PROJECT_SOURCE_DIR}/demo ${CMAKE_BINARY_DIR}/demo)
endif()
