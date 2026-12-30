# Tests for the afterglow_juce module: the controller's worker, shutdown and commands on the
# fake API, the transport against a local HTTP server, the gate and the screens' words.
# NEEDS_CURL: on Linux, afterglow_juce refuses to build without curl (CurlCheck.h).
juce_add_console_app(afterglow_juce_tests PRODUCT_NAME "afterglow_juce_tests" NEEDS_CURL TRUE)
target_sources(afterglow_juce_tests PRIVATE
    test_main.cpp
    controller_test.cpp
    controller_words_test.cpp
    controller_migration_test.cpp
    controller_recheck_test.cpp
    controller_content_test.cpp
    closing_test.cpp
    closing_threads_test.cpp
    diagnostics_test.cpp
    branding_test.cpp
    look_and_size_test.cpp
    screen_text_test.cpp
    languages_test.cpp
    transport_test.cpp
    transport_linux_test.cpp
    open_page_test.cpp
    feedback_outbox_test.cpp
    feedback_form_test.cpp
    feedback_use_test.cpp
    gate_test.cpp
    real_api_test.cpp
    machine_ports_test.cpp
    screens_test.cpp
    screens_showing_test.cpp
    screens_fields_test.cpp
    test_mode_test.cpp
    buy_and_trial_screens_test.cpp
    download_screens_test.cpp
    update_download_test.cpp
    preview_test.cpp
    theme_test.cpp
    window_drawn_test.cpp
    layout_test.cpp
    layout_updates_test.cpp
    logo_test.cpp
    window_routes_test.cpp
    window_sheet_test.cpp
    icon_fuzz_test.cpp
    public_names_test.cpp
    macro_names_test.cpp
    update_row_test.cpp
    window_focus_test.cpp
    float_with_host_test.cpp
    host_typing_test.cpp
    window_details_test.cpp
    service_words_test.cpp
    client_codes_test.cpp)
target_compile_definitions(afterglow_juce_tests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_STANDALONE_APPLICATION=1
    AFTERGLOW_VECTORS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../vectors")
target_link_libraries(afterglow_juce_tests PRIVATE
    afterglow_juce afterglow_test_fakes juce::juce_gui_basics Catch2::Catch2
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
include(FetchContent)
FetchContent_GetProperties(Catch2) # fetched by afterglow_juce/core/tests
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux") # see x11_atoms.cpp
    find_package(X11 REQUIRED)
    target_sources(afterglow_juce_tests PRIVATE x11_atoms.cpp)
    target_link_libraries(afterglow_juce_tests PRIVATE X11::X11)
endif()
# Long enough for the slowest, the icon fuzz test: over two minutes on a slow Windows laptop.
# The sanitizers slow the previews, hundreds of pictures, several times over.
set(test_seconds 300)
if(AFTERGLOW_SANITIZE)
    set(test_seconds 1200)
endif()
catch_discover_tests(afterglow_juce_tests PROPERTIES TIMEOUT ${test_seconds})
get_target_property(afterglow_juce_test_sources afterglow_juce_tests SOURCES)
list(TRANSFORM afterglow_juce_test_sources PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)
afterglow_werror(afterglow_juce_tests ${afterglow_juce_test_sources})

# afterglow_juce_licence_logo() on a program of its own: its logo would be every other test's.
juce_add_console_app(afterglow_juce_logo_tests PRODUCT_NAME "afterglow_juce_logo_tests" NEEDS_CURL TRUE)
target_sources(afterglow_juce_logo_tests PRIVATE test_main.cpp build_logo_test.cpp)
target_compile_definitions(afterglow_juce_logo_tests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(afterglow_juce_logo_tests PRIVATE
    afterglow_juce juce::juce_gui_basics Catch2::Catch2
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
afterglow_juce_licence_logo(afterglow_juce_logo_tests fixtures/licence_logo.svg)
# The module as a plugin compiles it whose project leaves CMake's default: GCC's own dialect,
# where unix and linux are macros.
set_target_properties(afterglow_juce_logo_tests PROPERTIES CXX_EXTENSIONS ON)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(afterglow_juce_logo_tests PRIVATE x11_atoms.cpp)
    target_link_libraries(afterglow_juce_logo_tests PRIVATE X11::X11)
endif()
catch_discover_tests(afterglow_juce_logo_tests PROPERTIES TIMEOUT 60)
afterglow_werror(afterglow_juce_logo_tests ${CMAKE_CURRENT_SOURCE_DIR}/test_main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/build_logo_test.cpp)

# CurlCheck.h, compiled as a Linux build would compile it, on every system: the compiler is run
# on each file directly, every time (one of them must not compile).
if(MSVC)
    set(syntax_only /nologo /Zs /std:c++17)
else()
    set(syntax_only -fsyntax-only -std=c++17)
endif()
foreach(curl_case linux_without_curl linux_with_curl)
    add_test(NAME afterglow_juce_curl_check_${curl_case}
        COMMAND ${CMAKE_CXX_COMPILER} ${syntax_only}
                ${CMAKE_CURRENT_SOURCE_DIR}/curl_check/${curl_case}.cpp)
endforeach()
set_tests_properties(afterglow_juce_curl_check_linux_without_curl PROPERTIES
    PASS_REGULAR_EXPRESSION "afterglow_juce needs curl on Linux")

# JuceCompat.h's floor, the same way: JUCE 7.0.2 must not compile, 7.0.3 must.
foreach(floor_case below_floor at_floor)
    add_test(NAME afterglow_juce_juce_floor_${floor_case}
        COMMAND ${CMAKE_CXX_COMPILER} ${syntax_only}
                ${CMAKE_CURRENT_SOURCE_DIR}/juce_floor/${floor_case}.cpp)
endforeach()
set_tests_properties(afterglow_juce_juce_floor_below_floor PROPERTIES
    PASS_REGULAR_EXPRESSION "afterglow_juce needs JUCE 7.0.3 or later")

# Whoever copies the module's folder alone gets its licence with it: the same as the SDK's.
add_test(NAME afterglow_juce_module_licence
    COMMAND ${CMAKE_COMMAND} -E compare_files ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE
            ${CMAKE_CURRENT_SOURCE_DIR}/../../LICENSE)

# An SDK answer asked for and not used warns, whichever it is (0 uses them all). The build system
# compiles these when the test runs: the file includes standard headers, which MSVC run directly
# finds only in a developer prompt. One at a time, as they share the build folder.
foreach(ignored RANGE 0 7)
    set(name afterglow_juce_ignored_answer_${ignored})
    add_library(${name} OBJECT EXCLUDE_FROM_ALL ignored_answer/ignored_answer.cpp)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../core/include)
    target_compile_features(${name} PRIVATE cxx_std_17)
    target_compile_definitions(${name} PRIVATE IGNORED=${ignored})
    target_compile_options(${name} PRIVATE
        $<IF:$<CXX_COMPILER_ID:MSVC>,/we4834,-Werror=unused-result>)
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${name} --config $<CONFIG>)
    set_tests_properties(${name} PROPERTIES RESOURCE_LOCK afterglow_build_folder)
endforeach()
set_tests_properties(afterglow_juce_ignored_answer_1 afterglow_juce_ignored_answer_2
    afterglow_juce_ignored_answer_3 afterglow_juce_ignored_answer_4 afterglow_juce_ignored_answer_5
    afterglow_juce_ignored_answer_6 afterglow_juce_ignored_answer_7 PROPERTIES
    PASS_REGULAR_EXPRESSION "nodiscard|C4834")

# HiddenSymbols.cmake reads what nm says, C names too: echo stands in for nm, and says the
# "binary" it is given.
find_program(AFTERGLOW_ECHO echo)
if(AFTERGLOW_ECHO)
    foreach(symbol _afterglow_crypto_wipe __ZN9afterglow8Licensing4tickEx _GetPluginFactory)
        add_test(NAME afterglow_juce_exported${symbol}
            COMMAND ${CMAKE_COMMAND} "-DBINARY=0000000000001000 T ${symbol}" -DNM=${AFTERGLOW_ECHO}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/HiddenSymbols.cmake)
    endforeach()
    set_tests_properties(afterglow_juce_exported_afterglow_crypto_wipe
        afterglow_juce_exported__ZN9afterglow8Licensing4tickEx PROPERTIES
        PASS_REGULAR_EXPRESSION "1 of the SDK's are exported")
endif()
