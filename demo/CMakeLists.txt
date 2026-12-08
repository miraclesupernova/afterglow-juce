# The demo plugin: a gain effect gated by an Afterglow licence, as VST3, AU, CLAP, AAX and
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

set(demo_name "Afterglow Demo")
set(demo_code AgDm)
set(demo_id audio.afterglow.demo)

# AAX, for Pro Tools, on macOS and Windows. JUCE 8 and later carry Avid's AAX SDK; JUCE 7
# needs Avid's own copy, given by path and never committed (it is under Avid's licence). An
# unsigned AAX loads only in a Pro Tools developer build; a shipped one is signed with PACE's
# tools first.
set(AFTERGLOW_AAX_SDK_PATH "" CACHE PATH "Avid's AAX SDK, for JUCE 7 (JUCE 8 and later carry it)")
set(demo_formats VST3 AU Standalone)
if(APPLE OR WIN32)
    if(AFTERGLOW_AAX_SDK_PATH)
        juce_set_aax_sdk_path("${AFTERGLOW_AAX_SDK_PATH}")
        list(APPEND demo_formats AAX)
    elseif(_afterglow_juce_release VERSION_GREATER_EQUAL 8.0.0)
        list(APPEND demo_formats AAX)
    endif()
endif()

juce_add_plugin(AfterglowDemo
    COMPANY_NAME "Miracle Supernova OÜ"
    COMPANY_WEBSITE "https://afterglow.audio"
    PRODUCT_NAME "${demo_name}"
    BUNDLE_ID ${demo_id}
    # The demo's own version, not the SDK's: update checks compare it with the releases
    # published for it, so it must not move each time the SDK does.
    VERSION 0.1.0
    PLUGIN_MANUFACTURER_CODE Aftg
    PLUGIN_CODE ${demo_code}
    FORMATS ${demo_formats}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    # Linux: JUCE reaches https:// only through curl (afterglow_juce refuses to build without).
    NEEDS_CURL TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
clap_juce_extensions_plugin(TARGET AfterglowDemo
    CLAP_ID "${demo_id}"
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
get_target_property(demo_sources AfterglowDemo SOURCES)
list(FILTER demo_sources INCLUDE REGEX "^Source/")
list(TRANSFORM demo_sources PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)
afterglow_werror(AfterglowDemo ${demo_sources})
