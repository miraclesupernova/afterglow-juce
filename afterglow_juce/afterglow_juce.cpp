// Unity source for the afterglow_juce module, compiled once by JUCE's module system. The
// sources below use the headers above them, so clang-format must not regroup these includes.
// clang-format off
#include "afterglow_juce.h"
#include "CurlCheck.h"
#include "LicenseWorker.h"

#include <afterglow/platform/desktop.hpp>
#include <afterglow/platform/file_lock.hpp>
#include <afterglow/platform/file_storage.hpp>
#include <afterglow/platform/machine_id.hpp>
#include <afterglow/platform/new_file.hpp>
#include <afterglow/platform/paths.hpp>
#include <afterglow/platform/system.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <limits>
#include <mutex>
#include <system_error>
#include <thread>

// Host and plugin format come from here; every plugin build has the module (tests may not).
#if JUCE_MODULE_AVAILABLE_juce_audio_processors
#include <juce_audio_processors/juce_audio_processors.h>
#endif

// The SDK's own sources reach its internals (afterglow::juce_adapter::detail) unqualified.
namespace afterglow::juce_adapter {
using namespace detail;
} // namespace afterglow::juce_adapter

#include "DeviceDetails.cpp"
#include "OpenPage.cpp"
#include "JuceTransport.cpp"
#include "CallLog.cpp"
#include "MachineBackend.cpp"
#include "UpdateDownload.cpp"
#include "LicenseController.cpp"
#include "LicenseWorker.cpp"
#include "LicenseWorkerUpdates.cpp"
#include "LicenseWorkerContent.cpp"
#include "LicenseWorkerDiagnostics.cpp"
#include "View.cpp"
#include "FeedbackOutbox.cpp"
#include "ScreenText.cpp"
#include "ThemeDerive.cpp"
#include "Branding.cpp"
#include "BrandingContrast.cpp"
#include "Logo.cpp"
#include "Messages.cpp"
#include "OutcomeMessages.cpp"
#include "Diagnostics.cpp"
#include "Icons.cpp"
#include "GlassPaint.cpp"
#include "SkinFonts.cpp"
#include "SkinLookAndFeel.cpp"
#include "PoweredByLink.cpp"
#include "ScreenParts.cpp"
#include "SegmentedControl.cpp"
#include "ScreenChrome.cpp"
#include "HostFacts.cpp"
#include "FloatWithHost.cpp"
#include "WindowOpening.cpp"
#include "HostTyping.cpp"
#include "UpdateRow.cpp"
#include "ConfirmSheet.cpp"
#include "ScreenModel.cpp"
#include "ActivationComponent.cpp"
#include "ActivationStates.cpp"
#include "ActivationLook.cpp"
#include "ActivationPaint.cpp"
#include "ActivationLayout.cpp"
#include "ActivationBodies.cpp"
#include "ActivationKeys.cpp"
#include "ActivationFields.cpp"
#include "ActivationFiles.cpp"
#include "ActivationWindow.cpp"
#include "FeedbackComponent.cpp"
#include "FeedbackKeys.cpp"
#include "FeedbackLook.cpp"
#include "FeedbackWindow.cpp"
#include "ScreenPreview.cpp"
// clang-format on
