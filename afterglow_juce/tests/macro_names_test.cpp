// The module's header after the macros of X11's and Windows' own headers: this file doesn't
// build if a public name of the SDK's is one of them. JUCE's headers come first, as they don't
// compile after such macros themselves.
// clang-format off: the order is the test
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "system_macros.hpp"

#include <afterglow_juce/afterglow_juce.h>
// clang-format on

TEST_CASE("the module's names are no macros of X11's or Windows'", "[public]") {
    CHECK(afterglow::juce_adapter::LegacyLicense::none().kind() ==
          afterglow::juce_adapter::LegacyLicense::Kind::Nothing);
}
