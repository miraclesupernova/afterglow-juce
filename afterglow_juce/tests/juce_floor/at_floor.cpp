// JUCE 7.0.3, the floor: JuceCompat.h lets it through, on the JUCE 7 font path. The stub is the
// only part of juce::Font that path uses.
#define JUCE_VERSION 0x070003
namespace juce {
struct Font {
    enum { plain = 0, bold = 1 };
    Font(float, int) {}
};
} // namespace juce
#include "../../JuceCompat.h"
