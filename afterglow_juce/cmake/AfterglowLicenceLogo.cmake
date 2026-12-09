# afterglow_juce_licence_logo(<target> <file>): the licence window's logo, from a file, with no
# C++. <file> is an SVG (best: sharp at any scale) or a PNG, square, relative to the calling
# folder. <target> is the one that links afterglow_juce: for a plugin, the name given to
# juce_add_plugin (its shared code, which every format builds from), not MyPlugin_VST3.
#
#   include(path/to/afterglow_juce/cmake/AfterglowLicenceLogo.cmake) # FetchContent: already in
#   afterglow_juce_licence_logo(MyPlugin Resources/logo.svg)
#
# The file's bytes are compiled into the target in a namespace of the SDK's own, so they never
# meet the plugin's BinaryData. Branding::logo set in code still wins over it. Editing the file
# reconfigures the build.
function(afterglow_juce_licence_logo target file)
    if(NOT TARGET ${target})
        message(FATAL_ERROR "afterglow_juce_licence_logo: no target named '${target}'")
    endif()
    get_target_property(already ${target} AFTERGLOW_JUCE_LICENCE_LOGO)
    if(already)
        message(FATAL_ERROR "afterglow_juce_licence_logo: '${target}' already has a logo (${already})")
    endif()
    get_filename_component(path "${file}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT EXISTS "${path}" OR IS_DIRECTORY "${path}")
        message(FATAL_ERROR "afterglow_juce_licence_logo: no file at '${path}'")
    endif()
    get_filename_component(extension "${path}" LAST_EXT)
    string(TOLOWER "${extension}" extension)
    if(NOT extension MATCHES "^\\.(svg|png)$")
        message(FATAL_ERROR "afterglow_juce_licence_logo: '${path}' is not an SVG or a PNG")
    endif()

    file(READ "${path}" hex HEX)
    string(LENGTH "${hex}" digits)
    if(digits EQUAL 0)
        message(FATAL_ERROR "afterglow_juce_licence_logo: '${path}' is empty")
    endif()
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
    string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" bytes "${bytes}")
    get_filename_component(name "${path}" NAME)
    set(source "${CMAKE_CURRENT_BINARY_DIR}/afterglow_juce_licence_logo/${target}_licence_logo.cpp")
    file(CONFIGURE OUTPUT "${source}" @ONLY CONTENT
"// Written by afterglow_juce_licence_logo() from @name@: the licence window's logo.
#include <cstddef>

namespace afterglow::juce_adapter::licence_logo {
extern const unsigned char data[];
extern const std::size_t size;
const unsigned char data[] = {
@bytes@};
const std::size_t size = sizeof(data);
} // namespace afterglow::juce_adapter::licence_logo
")
    target_sources(${target} PRIVATE "${source}")
    target_compile_definitions(${target} PRIVATE AFTERGLOW_JUCE_LICENCE_LOGO=1)
    set_target_properties(${target} PROPERTIES AFTERGLOW_JUCE_LICENCE_LOGO "${path}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
endfunction()
