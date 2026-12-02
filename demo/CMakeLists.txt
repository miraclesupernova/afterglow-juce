# The demo plugin: a gain effect gated by an Afterglow licence, as VST3, AU, CLAP and
# Standalone. It is the worked example of afterglow_juce.
#
# Its seller comes from cache variables, so one source builds against any account; unset,
# it shows BAD_CONFIG:
#   -DAFTERGLOW_DEMO_ACCOUNT=acc_... -DAFTERGLOW_DEMO_PRODUCT=prd_...
#   -DAFTERGLOW_DEMO_KEY=agpk_test_... -DAFTERGLOW_DEMO_SIGNING_KEYS="kid:base64url ..."
#   -DAFTERGLOW_DEMO_API=https://...   (default: production)
set(AFTERGLOW_DEMO_ACCOUNT "" CACHE STRING "The demo's account ID")
set(AFTERGLOW_DEMO_PRODUCT "" CACHE STRING "The demo's product ID")
set(AFTERGLOW_DEMO_KEY "" CACHE STRING "The demo's publishable key")
set(AFTERGLOW_DEMO_SIGNING_KEYS "" CACHE STRING "The account's signing keys: kid:base64url, space-separated")
set(AFTERGLOW_DEMO_API "https://api.afterglow.audio" CACHE STRING "The API base URL")

juce_add_plugin(AfterglowDemo
    COMPANY_NAME "Miracle Supernova OÜ"
    COMPANY_WEBSITE "https://afterglow.audio"
    PRODUCT_NAME "Afterglow Demo"
    BUNDLE_ID audio.afterglow.demo
    PLUGIN_MANUFACTURER_CODE Aftg
    PLUGIN_CODE AgDm
    FORMATS VST3 AU Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
clap_juce_extensions_plugin(TARGET AfterglowDemo
    CLAP_ID "audio.afterglow.demo"
    CLAP_FEATURES audio-effect utility)

target_sources(AfterglowDemo PRIVATE
    Source/DemoProcessor.cpp
    Source/DemoEditor.cpp
    Source/DemoConfig.cpp)
target_compile_definitions(AfterglowDemo PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    AFTERGLOW_DEMO_ACCOUNT="${AFTERGLOW_DEMO_ACCOUNT}"
    AFTERGLOW_DEMO_PRODUCT="${AFTERGLOW_DEMO_PRODUCT}"
    AFTERGLOW_DEMO_KEY="${AFTERGLOW_DEMO_KEY}"
    AFTERGLOW_DEMO_SIGNING_KEYS="${AFTERGLOW_DEMO_SIGNING_KEYS}"
    AFTERGLOW_DEMO_API="${AFTERGLOW_DEMO_API}")
target_link_libraries(AfterglowDemo
    PRIVATE afterglow_juce juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)
if(AFTERGLOW_WARNINGS_AS_ERRORS AND NOT MSVC)
    target_compile_options(AfterglowDemo PRIVATE -Werror)
endif()
