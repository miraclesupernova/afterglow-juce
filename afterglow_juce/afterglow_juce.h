/// @file afterglow_juce.h
/// JUCE module header for the Afterglow licensing SDK: the JUCE adapter around afterglow-core.
///
/// Add it to a plugin with juce_add_module(path/to/afterglow_juce), link afterglow_juce and
/// afterglow::platform, and define afterglow::juce_adapter::pluginConfig() (PluginConfig.h).
/// The demo plugin (../demo) is the worked example.

/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 afterglow_juce
  vendor:             afterglow
  version:            0.1.0
  name:               Afterglow licensing
  description:        Activation, validation, offline files and floating leases for Afterglow.
  website:            https://afterglow.audio
  license:            MIT
  minimumCppStandard: 17

  dependencies:       juce_core, juce_events, juce_gui_basics, juce_audio_basics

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

#include <afterglow/coverage.hpp>
#include <afterglow/licensing.hpp>
#include <afterglow/offline_file.hpp>

#include "JuceCompat.h"
#include "PluginConfig.h"
#include "JuceTransport.h"
#include "LicenseController.h"
#include "PluginSession.h"
#include "LicenseGate.h"
#include "Messages.h"
#include "SkinLookAndFeel.h"
#include "ActivationComponent.h"
// clang-format on
