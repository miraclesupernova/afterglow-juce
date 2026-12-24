# Afterglow JUCE SDK: top-level build.
#
# The SDK is the afterglow_juce module folder, which a plugin adds with juce_add_module (or
# Projucer) and which compiles everything it needs. This build is for the SDK itself: the core
# and the platform adapters as libraries (no JUCE), their tests, and with AFTERGLOW_BUILD_JUCE,
# JUCE, the module's tests and the demo plugin.
cmake_minimum_required(VERSION 3.24)
project(afterglow_sdk VERSION 0.11.0 LANGUAGES C CXX)

# afterglow_juce_licence_logo(): the licence window's logo from a file, for a plugin's build.
include(${CMAKE_CURRENT_SOURCE_DIR}/afterglow_juce/cmake/AfterglowLicenceLogo.cmake)

# Pulled into a plugin's build (FetchContent, add_subdirectory): there is nothing to build here,
# only the module folder to add.
if(NOT PROJECT_IS_TOP_LEVEL)
    return()
endif()

option(AFTERGLOW_BUILD_TESTS "Build the SDK's tests" ON)
option(AFTERGLOW_BUILD_JUCE "Fetch JUCE; build the afterglow_juce tests and the demo plugin" OFF)
option(AFTERGLOW_WARNINGS_AS_ERRORS "Treat warnings as errors in SDK code" ON)
option(AFTERGLOW_SANITIZE "Build everything here with AddressSanitizer and UndefinedBehaviorSanitizer (tests only)" OFF)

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

# The sanitizers, for the tests: a read past a buffer or an overflow in a parser stops the test
# that caused it. Never for a build that ships.
if(AFTERGLOW_SANITIZE)
    if(MSVC)
        add_compile_options(/fsanitize=address)
    else()
        add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all
                            -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

add_subdirectory(afterglow_juce/third_party/monocypher)

add_subdirectory(afterglow_juce/core)

if(AFTERGLOW_BUILD_TESTS)
    enable_testing()
    add_subdirectory(afterglow_juce/core/tests)
    # The module folder is the whole SDK: nothing in it may reach outside it.
    add_test(NAME afterglow_juce_self_contained
        COMMAND ${CMAKE_COMMAND} -DMODULE_DIR=${PROJECT_SOURCE_DIR}/afterglow_juce
                -P ${PROJECT_SOURCE_DIR}/afterglow_juce/tests/self_contained.cmake)
endif()

add_subdirectory(afterglow_juce/platform)


if(AFTERGLOW_BUILD_JUCE)
    # JUCE, the afterglow_juce module, its tests and the demo plugin (AFTERGLOW_BUILD_JUCE).
    # AFTERGLOW_JUCE_VERSION picks the JUCE release (cmake/AfterglowJuce.cmake).
    if(APPLE)
        enable_language(OBJCXX)
    endif()
    include(cmake/AfterglowJuce.cmake)

    juce_add_module(${PROJECT_SOURCE_DIR}/afterglow_juce)

    if(AFTERGLOW_BUILD_TESTS)
        add_subdirectory(${PROJECT_SOURCE_DIR}/afterglow_juce/tests ${CMAKE_BINARY_DIR}/afterglow_juce_tests)
    endif()
    add_subdirectory(${PROJECT_SOURCE_DIR}/demo ${CMAKE_BINARY_DIR}/demo)
endif()
