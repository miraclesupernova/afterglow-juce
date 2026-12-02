# Tests for the afterglow_juce module: the controller's worker, shutdown and commands on the
# fake API, the transport against a local HTTP server, the gate and the screens' words.
juce_add_console_app(afterglow_juce_tests PRODUCT_NAME "afterglow_juce_tests")
target_sources(afterglow_juce_tests PRIVATE
    test_main.cpp
    controller_test.cpp
    transport_test.cpp
    gate_test.cpp
    real_api_test.cpp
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
