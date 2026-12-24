/// @file HostFacts.h
/// What the SDK does differently in particular hosts, decided in one place. Internal.
#pragma once

namespace afterglow::juce_adapter::detail {

/// The host this binary runs in. A test sets them to play a host.
struct HostFacts {
    bool floatsPlugins = false; ///< Pro Tools, in any format: plugin windows float above ours.
    bool reaper = false;
};

/// This binary's host, looked up the first time. Message thread only.
HostFacts& hostFacts();

} // namespace afterglow::juce_adapter::detail
