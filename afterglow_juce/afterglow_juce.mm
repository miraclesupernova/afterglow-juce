// The module's unity source on Apple: JUCE compiles this file there instead of
// afterglow_juce.cpp, as Objective-C++, so the transport can use NSURLSession
// (JuceTransportApple.mm).

// juce_add_plugin hides the symbols of C and C++ files, but not of Objective-C++ ones, so this
// one hides its own: a host may have other plugins with this module, of other versions, loaded.
// What the system, the standard library and JUCE declare comes first: hidden, their functions
// would be looked for in the plugin alone.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#if JUCE_MODULE_AVAILABLE_juce_audio_processors
#include <juce_audio_processors/juce_audio_processors.h>
#endif

#if JUCE_MAC
#import <AppKit/AppKit.h>
#include <SystemConfiguration/SystemConfiguration.h>
#endif
#import <Foundation/Foundation.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <dlfcn.h>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <mach-o/dyld.h>
#include <map>
#include <memory>
#include <mutex>
#include <objc/message.h>
#include <objc/runtime.h>
#include <optional>
#include <pthread.h>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#pragma GCC visibility push(hidden)
#include "afterglow_juce.cpp"
#pragma GCC visibility pop
