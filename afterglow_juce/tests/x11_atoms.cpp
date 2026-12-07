// Linux only: the X atoms a window manager creates, created for the tests' virtual display.
// JUCE before 9 looks these up without creating them, and a display with no window manager
// (xvfb in CI) has none, so the first window would be given atom 0 and X would end the run.
// Every desktop's window manager creates them, so plugins in use never meet this.
#include <X11/Xlib.h>
#include <initializer_list>

namespace afterglow::test {

void createWindowManagerAtoms() {
    Display* display = XOpenDisplay(nullptr);
    if (display == nullptr) {
        return; // no display: the window tests will say so themselves
    }
    // Every name in JUCE 7 and 8's atom table that it looks up without creating.
    for (const char* name :
         {"WM_PROTOCOLS", "WM_TAKE_FOCUS", "WM_DELETE_WINDOW", "_NET_WM_PING", "WM_CHANGE_STATE",
          "WM_STATE", "_NET_WM_WINDOW_TYPE", "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN"}) {
        XInternAtom(display, name, False);
    }
    // Left open until the run ends: an X server with no clients left resets, and forgets every
    // atom made since it started.
}

} // namespace afterglow::test
