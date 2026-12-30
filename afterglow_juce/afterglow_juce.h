/// @file afterglow_juce.h
/// JUCE module header for the Afterglow licensing SDK: the JUCE adapter around afterglow-core.
///
/// The folder is the whole SDK: the licensing core, the platform adapters and Monocypher are
/// compiled from it. Add it with juce_add_module(path/to/afterglow_juce) and link afterglow_juce,
/// or in Projucer with "Add a module from a specified folder", then define
/// afterglow::juce_adapter::pluginConfig() (PluginConfig.h). The demo plugin (../demo) is the
/// worked example.

/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 afterglow_juce
  vendor:             afterglow
  version:            1.0.0
  name:               Afterglow licensing
  description:        Activation, validation, offline files and floating leases for Afterglow.
  website:            https://afterglow.audio
  license:            MIT
  minimumCppStandard: 17

  dependencies:       juce_core, juce_events, juce_gui_basics, juce_audio_basics
  searchpaths:        core/include platform/include
  OSXFrameworks:      CoreFoundation Foundation IOKit SystemConfiguration
  windowsLibs:        bcrypt advapi32 userenv user32

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once
#define AFTERGLOW_JUCE_H_INCLUDED

// JUCE first: the Afterglow headers below use juce:: types. Order matters, so clang-format
// must not regroup these includes.
// clang-format off
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <afterglow/content.hpp>
#include <afterglow/coverage.hpp>
#include <afterglow/feedback.hpp>
#include <afterglow/licensing.hpp>
#include <afterglow/serial.hpp>
#include <afterglow/offline_file.hpp>
#include <afterglow/version.hpp>

#include "JuceCompat.h"
#include "OpenPage.h"
#include "PluginConfig.h"
#include "JuceTransport.h"
#include "CallLog.h"
#include "UpdateDownload.h"
#include "Backend.h"
#include "MessageLink.h"
#include "LicenseController.h"
#include "PluginSession.h"
#include "FeedbackOutbox.h"
#include "LicenseGate.h"
#include "ScreenText.h"
#include "Messages.h"
#include "Diagnostics.h"
#include "Branding.h"
#include "Theme.h"
#include "GlassPaint.h"
#include "Logo.h"
#include "Icons.h"
#include "SkinLookAndFeel.h"
#include "PoweredByLink.h"
#include "ScreenParts.h"
#include "ScreenChrome.h"
#include "HostFacts.h"
#include "FloatWithHost.h"
#include "WindowOpening.h"
#include "HostTyping.h"
#include "UpdateRow.h"
#include "ActivationComponent.h"
#include "ActivationWindow.h"
#include "FeedbackComponent.h"
#include "FeedbackWindow.h"
#include "ScreenPreview.h"
// clang-format on
