# JUCE for the SDK's own build: the module's tests and the demo plugin. A plugin that adds the
# SDK brings its own JUCE and never includes this file.
#
# AFTERGLOW_JUCE_VERSION picks a release from the table below, each pinned by the SHA-256 of its
# tarball so a moved tag cannot change what we build. CI builds and tests the oldest and the
# newest release of each major version, plus 9.0.3, a release a plugin ships on; the oldest it
# passes on is the oldest supported
# (afterglow_juce/JuceCompat.h). To reuse a checkout, set FETCHCONTENT_SOURCE_DIR_JUCE.
#
# JUCE has no CLAP format; clap-juce-extensions adds it, pinned by commit (it needs its git
# submodules, so it cannot come as a tarball).

set(AFTERGLOW_JUCE_VERSION "9.0.6" CACHE STRING "The JUCE release to build the module's tests and the demo against")

# The tag's tarball from github.com/juce-framework/JUCE/archive/refs/tags/<tag>.tar.gz.
set(_afterglow_juce_sha256_7.0.3 6d530f4eaec9a1a07e03f56f94867ec2647cee2516e4d45b5639dc00a153b7d0)
set(_afterglow_juce_sha256_7.0.14-security 13ba116cbb226b4ea3f00c321102886f51656583082ef9e61203b3245c5a94c8)
set(_afterglow_juce_sha256_8.0.0 0f526ca44fe1944869efedc26ce1d80a67de60a56678735614c58a1781004c83)
set(_afterglow_juce_sha256_8.0.17-security d37bab9f2330c50f42ba979575f6b55d5d3b23fa94221c2e57cac3abb69ac6d9)
set(_afterglow_juce_sha256_9.0.3 a81e5508b8a0efa483917794ebeaff56aed3075730c405a947734413f40c1aba)
set(_afterglow_juce_sha256_9.0.6 103e6c9d5f17f19bc7b5485a890573609d326513aad4db6b045181f4936ef424)

set(_afterglow_juce_sha256 "${_afterglow_juce_sha256_${AFTERGLOW_JUCE_VERSION}}")
if(FETCHCONTENT_SOURCE_DIR_JUCE)
    # A checkout: its own CMakeLists.txt says which release it is, whatever the cache says.
    set(_afterglow_juce_project "")
    if(EXISTS "${FETCHCONTENT_SOURCE_DIR_JUCE}/CMakeLists.txt")
        file(STRINGS "${FETCHCONTENT_SOURCE_DIR_JUCE}/CMakeLists.txt" _afterglow_juce_project
            REGEX "^project\\(JUCE VERSION " LIMIT_COUNT 1)
    endif()
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" _afterglow_juce_release "${_afterglow_juce_project}")
    if(NOT _afterglow_juce_release)
        message(FATAL_ERROR "FETCHCONTENT_SOURCE_DIR_JUCE '${FETCHCONTENT_SOURCE_DIR_JUCE}' isn't a JUCE checkout")
    endif()
elseif(_afterglow_juce_sha256)
    string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" _afterglow_juce_release "${AFTERGLOW_JUCE_VERSION}")
else()
    message(FATAL_ERROR
        "AFTERGLOW_JUCE_VERSION '${AFTERGLOW_JUCE_VERSION}' isn't one the SDK pins: use one of "
        "7.0.3, 7.0.14-security, 8.0.0, 8.0.17-security, 9.0.3 or 9.0.6, add its tarball's SHA-256 to "
        "cmake/AfterglowJuce.cmake, or point FETCHCONTENT_SOURCE_DIR_JUCE at a checkout.")
endif()

# JUCE before 8.0.2 calls CGWindowListCreateImage, which the macOS 15 SDK makes unavailable to
# code built for macOS 15 and later only. Built for an older macOS, it is merely deprecated.
# JUCE builds its juceaide tool in a separate CMake run that only sees the environment, so set
# it there too.
if(APPLE AND _afterglow_juce_release VERSION_LESS 8.0.2)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS the builds run on" FORCE)
    endif()
    set(ENV{MACOSX_DEPLOYMENT_TARGET} "${CMAKE_OSX_DEPLOYMENT_TARGET}")
endif()

message(STATUS "JUCE: ${_afterglow_juce_release}")
include(FetchContent)
if(_afterglow_juce_sha256)
    set(_afterglow_juce_hash URL_HASH SHA256=${_afterglow_juce_sha256})
endif()
FetchContent_Declare(JUCE
    URL https://github.com/juce-framework/JUCE/archive/refs/tags/${AFTERGLOW_JUCE_VERSION}.tar.gz
    ${_afterglow_juce_hash})
FetchContent_Declare(clap_juce_extensions
    GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
    GIT_TAG 6bde108329ff9fc24404b79b8b397261a75cf6a8 # 2026-11-06
    GIT_SUBMODULES_RECURSE TRUE)
FetchContent_MakeAvailable(JUCE clap_juce_extensions)

# afterglow_werror(<target> <source>...): warnings are errors in these sources, our own, as
# <target> compiles them; never in JUCE's, which the target compiles too and which warn under
# compilers newer than the JUCE release (JUCE 7 on today's Xcode, for one). JUCE's headers are
# system headers here for the same reason: what they declare still warns where our code uses
# it (a deprecation, say), but not what they do inside. The module's own code is held to this
# on every JUCE version, as a plugin's warning flags will see it. Not on MSVC, where the JUCE
# targets have never been built with /WX.
function(afterglow_werror target)
    if(NOT AFTERGLOW_WARNINGS_AS_ERRORS OR MSVC)
        return()
    endif()
    target_include_directories(${target} SYSTEM PRIVATE ${JUCE_MODULES_DIR})
    # The module's own sources: the adapter (the .mm on Apple, the .cpp elsewhere: JUCE picks
    # one) and the core. Not Monocypher's, which is vendored as upstream ships it.
    set_property(SOURCE ${ARGN} ${PROJECT_SOURCE_DIR}/afterglow_juce/afterglow_juce.cpp
        ${PROJECT_SOURCE_DIR}/afterglow_juce/afterglow_juce.mm
        ${PROJECT_SOURCE_DIR}/afterglow_juce/afterglow_juce_core.cpp
        TARGET_DIRECTORY ${target} APPEND PROPERTY COMPILE_OPTIONS -Werror
        # Newer Apple clang warns of an int made a float under JUCE's flags; older clang only
        # when asked, so ask, and every Xcode fails on it alike.
        $<$<CXX_COMPILER_ID:AppleClang,Clang>:-Wimplicit-int-float-conversion>)
endfunction()
