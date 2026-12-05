# Tests for the afterglow_juce module: the controller's worker, shutdown and commands on the
# fake API, the transport against a local HTTP server, the gate and the screens' words.
# NEEDS_CURL: on Linux, afterglow_juce refuses to build without curl (CurlCheck.h).
juce_add_console_app(afterglow_juce_tests PRODUCT_NAME "afterglow_juce_tests" NEEDS_CURL TRUE)
target_sources(afterglow_juce_tests PRIVATE
    test_main.cpp
    controller_test.cpp
    transport_test.cpp
    gate_test.cpp
    real_api_test.cpp
    machine_ports_test.cpp
    screens_test.cpp)
target_compile_definitions(afterglow_juce_tests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(afterglow_juce_tests PRIVATE
    afterglow_juce afterglow_test_fakes juce::juce_gui_basics Catch2::Catch2
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
include(FetchContent)
FetchContent_GetProperties(Catch2) # fetched by afterglow-core/tests
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(afterglow_juce_tests PROPERTIES TIMEOUT 60)
if(AFTERGLOW_WARNINGS_AS_ERRORS AND NOT MSVC)
    target_compile_options(afterglow_juce_tests PRIVATE -Werror)
endif()

# CurlCheck.h, compiled as a Linux build would compile it, on every system: the compiler is run
# on each file directly, every time (one of them must not compile).
if(MSVC)
    set(curl_check_syntax_only /nologo /Zs)
else()
    set(curl_check_syntax_only -fsyntax-only)
endif()
foreach(curl_case linux_without_curl linux_with_curl)
    add_test(NAME afterglow_juce_curl_check_${curl_case}
        COMMAND ${CMAKE_CXX_COMPILER} ${curl_check_syntax_only}
                ${CMAKE_CURRENT_SOURCE_DIR}/curl_check/${curl_case}.cpp)
endforeach()
set_tests_properties(afterglow_juce_curl_check_linux_without_curl PROPERTIES
    PASS_REGULAR_EXPRESSION "afterglow_juce needs curl on Linux")
