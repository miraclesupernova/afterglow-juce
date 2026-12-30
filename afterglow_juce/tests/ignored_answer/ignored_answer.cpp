// The SDK's yes or no answers, each asked and then not used: a plugin that calls one and forgets
// the "if" would play for everybody, so the compiler has to say so. IGNORED picks the one to
// ignore; with 0 every answer is used, and the file must compile. PluginSession.h is compiled on
// the few names it needs of JUCE and the controller, so no JUCE is needed here.
#include <afterglow/api_client.hpp>
#include <afterglow/coverage.hpp>
#include <afterglow/license_state.hpp>

namespace juce {
struct AudioPlayHead {
    struct Position {
        bool hasValue() const { return false; }
        const Position* operator->() const { return this; }
        bool getIsPlaying() const { return false; }
        bool getIsRecording() const { return false; }
    };
    Position getPosition() const { return {}; }
};
template <typename T> struct SharedResourcePointer {
    T* operator->() const { return nullptr; }
    T& operator*() const { return *operator->(); }
};
} // namespace juce

namespace afterglow::juce_adapter {
struct LicenseController {
    Snapshot published() const { return {}; }
    void start() {}
    static std::int64_t nowMs() { return 0; }
};
} // namespace afterglow::juce_adapter

#include "../../PluginSession.h"

bool ask(afterglow::juce_adapter::PluginSession& session, const afterglow::Claims& claims,
         const afterglow::ApiConfig& config) {
#if IGNORED == 1
    session.audioEnabled(true);
#elif IGNORED == 2
    afterglow::hasEntitlement(claims, "stems", 0);
#elif IGNORED == 3
    afterglow::coversBuild(claims, "1.0.0", 0);
#elif IGNORED == 4
    afterglow::validConfig(config);
#elif IGNORED == 5
    afterglow::startSession({});
#elif IGNORED == 6
    afterglow::refreshSession({}, {}, {});
#elif IGNORED == 7
    afterglow::sessionAudioEnabled({});
#endif
    return session.audioEnabled(true) && afterglow::hasEntitlement(claims, "stems", 0) &&
           afterglow::coversBuild(claims, "1.0.0", 0) && afterglow::validConfig(config);
}
