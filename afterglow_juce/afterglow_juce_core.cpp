// The module's core: afterglow-core, then the platform adapters for this system. No JUCE: it
// is the same code the SDK's own CMake libraries build and test. JUCE compiles this file in
// every plugin that adds the module. The order is the build order the libraries use, so
// clang-format must not sort it.

// clang-format off
#include "core/src/serial.cpp"
#include "core/src/license_state.cpp"
#include "core/src/session.cpp"
#include "core/src/clock_guard.cpp"
#include "core/src/base64url.cpp"
#include "core/src/claims_json.cpp"
#include "core/src/token.cpp"
#include "core/src/trial.cpp"
#include "core/src/fingerprint.cpp"
#include "core/src/offline_file.cpp"
#include "core/src/license_cache.cpp"
#include "core/src/json.cpp"
#include "core/src/api_client.cpp"
#include "core/src/api_grant.cpp"
#include "core/src/api_updates.cpp"
#include "core/src/api_download.cpp"
#include "core/src/feedback.cpp"
#include "core/src/download.cpp"
#include "core/src/sha256.cpp"
#include "core/src/content.cpp"
#include "core/src/schedule.cpp"
#include "core/src/licensing.cpp"
#include "core/src/licensing_account.cpp"
#include "core/src/licensing_device.cpp"
#include "core/src/licensing_updates.cpp"
#include "core/src/licensing_events.cpp"
#include "core/src/licensing_file.cpp"
#include "core/src/licensing_save.cpp"
#include "core/src/licensing_seat.cpp"
#include "core/src/licensing_time.cpp"
#include "core/src/licensing_offline.cpp"
#include "core/src/coverage.cpp"

#include "platform/src/paths.cpp"
#include "platform/src/clock.cpp"
#include "platform/src/replace.cpp"
#include "platform/src/module_icon.cpp"
#include "platform/src/closable_thread.cpp"
#if defined(_WIN32)
#include "platform/src/paths_windows.cpp"
#include "platform/src/windows_io.cpp"
#include "platform/src/file_storage_windows.cpp"
#include "platform/src/replace_windows.cpp"
#include "platform/src/new_file_windows.cpp"
#include "platform/src/file_lock_windows.cpp"
#include "platform/src/machine_id_windows.cpp"
#include "platform/src/system_windows.cpp"
#include "platform/src/module_icon_windows.cpp"
#include "platform/src/closable_thread_windows.cpp"
#else
#include "platform/src/paths_posix.cpp"
#include "platform/src/posix_io.cpp"
#include "platform/src/file_storage_posix.cpp"
#include "platform/src/new_file_posix.cpp"
#include "platform/src/file_lock_posix.cpp"
#include "platform/src/system_posix.cpp"
#include "platform/src/closable_thread_posix.cpp"
#if defined(__APPLE__)
#include "platform/src/machine_id_mac.cpp"
#include "platform/src/module_icon_mac.cpp"
#else
#include "platform/src/machine_id_linux.cpp"
#include "platform/src/desktop_linux.cpp"
#endif
#endif
// clang-format on
