/// @file Diagnostics.h
/// The diagnostics a customer copies for support, and the lines PluginConfig::onDiagnostic
/// gets. Plain text for a person to read. Never a credential, token, serial, raw
/// machine ID, computer name or email: safe to paste anywhere.
#pragma once

namespace afterglow::juce_adapter {

struct View;

/// The button's label, and what the screen says once the report is on the clipboard.
inline constexpr const char* kCopyDiagnosticsLabel = "Copy diagnostics";
inline constexpr const char* kDiagnosticsCopied = "Copied. Paste it into your message to support.";

/// The whole report for this View: the build, the seller, the device, the licence, the
/// licence folder, the recent server calls and the settings. Times in UTC. nowUnix: when it is
/// copied; the View may be older, and the report gives both.
juce::String diagnosticsReport(const View& view, std::int64_t nowUnix);

/// A Unix time as "2026-12-07T10:15:02Z"; "-" for 0.
juce::String isoTime(std::int64_t unixSeconds);
/// One server call: "2026-12-07T10:15:02Z POST /v1/client/validations 200 312 ms agr_...".
juce::String callLine(const CallRecord& call);
/// A change of licence state: "2026-12-07T10:15:02Z state Unlicensed -> Licensed (VALID)".
/// from is empty for the first state of a run.
juce::String stateLine(std::int64_t atUnix, std::optional<LicenseState> from, LicenseState to,
                       const std::string& code);

} // namespace afterglow::juce_adapter
