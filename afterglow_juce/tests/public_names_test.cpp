// The SDK's public namespace holds only its API: a plugin may name its own types as the
// window's internal parts are named, and a class it calls ScreenPreview gets no way into the
// SDK's private members. These are compile-time checks: the file doesn't build otherwise.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <type_traits>
#include <utility>

namespace afterglow::juce_adapter {

// A plugin's own types, named as the window's parts are: they clash with nothing of the SDK's.
struct ScreenLabel {};
struct SegmentedControl {};
struct ConfirmSheet {};
struct ScreenModel {};
struct ScreenBadge {};
struct LogoChoice {};
struct SkinHolder {};
struct ScreenFrame {};
struct UpdateDownload {};
struct RecordingTransport {};
struct compat {};

// The name the previews use for their access: here, a plugin's, and no friend of the SDK's.
class ScreenPreview {
  public:
    template <typename T> static auto reach(T& c, int) -> decltype(c.view_, std::true_type{});
    template <typename T> static std::false_type reach(T&, long);
};

} // namespace afterglow::juce_adapter

namespace {

using afterglow::juce_adapter::ActivationComponent;
using afterglow::juce_adapter::LicenseController;
using afterglow::juce_adapter::ScreenPreview;

constexpr bool kReachesController =
    decltype(ScreenPreview::reach(std::declval<LicenseController&>(), 0))::value;

// Whether T declares a type named Typeface, which in its scope would hide juce::Typeface.
template <typename T, typename = void> struct NamesTypeface : std::false_type {};
template <typename T>
struct NamesTypeface<T, std::void_t<typename T::Typeface>> : std::true_type {};

} // namespace

TEST_CASE("the SDK's namespace leaves its internal names to the plugin", "[public]") {
    static_assert(!kReachesController, "a plugin's ScreenPreview is no friend of the SDK's");
    static_assert(!std::is_base_of_v<afterglow::juce_adapter::SkinHolder, ActivationComponent>);
    static_assert(std::is_base_of_v<juce::Component, ActivationComponent>);
    // Branding's choice of a face is a FontFace: inside Branding, Typeface is still JUCE's.
    using afterglow::juce_adapter::Branding;
    static_assert(!NamesTypeface<Branding>::value);
    static_assert(std::is_same_v<decltype(Branding::Fonts{}.body), Branding::FontFace>);
    CHECK_FALSE(kReachesController);
}
