# A project without JUCE that licenses itself with the SDK's core: the worked example, which the
# SDK's tests configure, build and run on its own.
cmake_minimum_required(VERSION 3.24)
project(licence_console LANGUAGES CXX)

# Here the SDK is the folder this example came in. In your own project, name a release's archive
# (URL and URL_HASH) instead of SOURCE_DIR, or copy the SDK in and use add_subdirectory().
include(FetchContent)
FetchContent_Declare(afterglow SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
FetchContent_MakeAvailable(afterglow)

add_executable(licence_console console.cpp)
# afterglow::platform is every port but the transport, on macOS, Linux and Windows, and brings
# afterglow::core. Link afterglow::core alone to bring all six ports yourself.
target_link_libraries(licence_console PRIVATE afterglow::platform)
