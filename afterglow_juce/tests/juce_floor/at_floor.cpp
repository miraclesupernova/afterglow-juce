// JUCE 7.0.3, the floor: JuceCompat.h lets it through, on the JUCE 7 font paths. The stubs are
// the only parts of juce::Font and juce::String those paths use.
#define JUCE_VERSION 0x070003
namespace juce {
struct String {};
struct Font {
    enum { plain = 0, bold = 1 };
    Font(float, int) {}
    float getStringWidthFloat(const String&) const { return 0.0F; }
};
} // namespace juce
#include "../../JuceCompat.h"
