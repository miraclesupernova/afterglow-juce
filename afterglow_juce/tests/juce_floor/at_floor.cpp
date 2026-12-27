// JUCE 7.0.3, the floor: JuceCompat.h lets it through, on the JUCE 7 font paths. The stubs are
// the only parts of juce::Font, juce::Typeface and juce::String those paths use, with JUCE 7's
// signatures.
#define JUCE_VERSION 0x070003
namespace juce {
struct String {};
struct Typeface {
    struct Ptr {};
};
struct Font {
    enum { plain = 0, bold = 1 };
    Font(float, int) {}
    Font(const String&, float, int) {}
    Font(const String&, const String&, float) {}
    explicit Font(const Typeface::Ptr&) {}
    Font withHeight(float) const { return *this; }
    float getHeight() const { return 1.0F; }
    float getHeightInPoints() const { return 1.0F; }
    float getStringWidthFloat(const String&) const { return 0.0F; }
};
} // namespace juce
#include "../../JuceCompat.h"
