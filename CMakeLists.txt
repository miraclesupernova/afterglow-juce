# Afterglow JUCE SDK: top-level build.
#
# The SDK is the afterglow_juce module folder, which a plugin adds with juce_add_module (or
# Projucer) and which compiles everything it needs. This build is for the SDK itself: the core
# and the platform adapters as libraries (no JUCE), their tests, and with AFTERGLOW_BUILD_JUCE,
# JUCE, the module's tests and the demo plugin.
cmake_minimum_required(VERSION 3.24)
project(afterglow_sdk VERSION 1.0.0 LANGUAGES C CXX)

# afterglow_juce_licence_logo(): the licence window's logo from a file, for a plugin's build.
include(${CMAKE_CURRENT_SOURCE_DIR}/afterglow_juce/cmake/AfterglowLicenceLogo.cmake)

# Pulled into another project's build (FetchContent, add_subdirectory). A JUCE plugin adds the
# module folder, which compiles everything itself. A project without JUCE links afterglow::core
# (the licensing, over ports it implements) or afterglow::platform (the core, and every port but
# the transport). They are built only when something links them, and the warnings are the
# project's own business, so ours are none here.
if(NOT PROJECT_IS_TOP_LEVEL)
    if(NOT TARGET afterglow::core)
        add_library(afterglow_sdk_warnings INTERFACE)
        add_library(afterglow::warnings ALIAS afterglow_sdk_warnings)
        add_subdirectory(afterglow_juce/third_party/monocypher EXCLUDE_FROM_ALL)
        add_subdirectory(afterglow_juce/core EXCLUDE_FROM_ALL)
        add_subdirectory(afterglow_juce/platform EXCLUDE_FROM_ALL)
    endif()
    return()
endif()

option(AFTERGLOW_BUILD_TESTS "Build the SDK's tests" ON)
option(AFTERGLOW_BUILD_JUCE "Fetch JUCE; build the afterglow_juce tests and the demo plugin" OFF)
option(AFTERGLOW_WARNINGS_AS_ERRORS "Treat warnings as errors in SDK code" ON)
set(AFTERGLOW_SANITIZE OFF CACHE STRING "Build everything here, JUCE too, with a sanitizer (tests only, no demo): ON for AddressSanitizer and UndefinedBehaviorSanitizer, THREAD for ThreadSanitizer")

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
    if(AFTERGLOW_SANITIZE STREQUAL "THREAD")
        add_compile_options(-fsanitize=thread -O1 -fno-omit-frame-pointer)
        add_link_options(-fsanitize=thread)
    elseif(MSVC)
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

if(AFTERGLOW_BUILD_TESTS)
    # The console example under our own warnings; then, as projects of their own, the example
    # and one that adds the SDK and links nothing of it.
    add_executable(afterglow_console_example afterglow_juce/core/example/console.cpp)
    target_link_libraries(afterglow_console_example PRIVATE afterglow::platform afterglow::warnings)
    add_test(NAME afterglow_core_without_juce
        COMMAND ${CMAKE_COMMAND} -DSDK_DIR=${PROJECT_SOURCE_DIR}
                -DWORK_DIR=${CMAKE_BINARY_DIR}/without_juce -DGENERATOR=${CMAKE_GENERATOR}
                -DPLATFORM=${CMAKE_GENERATOR_PLATFORM} -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
                -DCXX=${CMAKE_CXX_COMPILER} -DCC=${CMAKE_C_COMPILER} -DCONFIG=$<CONFIG>
                -P ${PROJECT_SOURCE_DIR}/afterglow_juce/core/tests/without_juce.cmake)
endif()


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
    if(NOT AFTERGLOW_SANITIZE) # building a plugin loads it, in tools that have no sanitizer
        add_subdirectory(${PROJECT_SOURCE_DIR}/demo ${CMAKE_BINARY_DIR}/demo)
    endif()
    if(AFTERGLOW_BUILD_TESTS AND APPLE AND NOT AFTERGLOW_SANITIZE)
        # Two plugins with this module, of different versions, may be loaded in one host.
        add_test(NAME afterglow_juce_symbols_are_hidden
            COMMAND ${CMAKE_COMMAND} -DBINARY=$<TARGET_FILE:AfterglowDemo_VST3> -DNM=${CMAKE_NM}
                    -P ${PROJECT_SOURCE_DIR}/cmake/HiddenSymbols.cmake)
    endif()
endif()
