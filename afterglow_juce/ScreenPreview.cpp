// previewScreens(): the made-up states, drawn. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace detail {

/// Shows a made-up View on a controller that never starts, and does on the screens what only
/// a person would (typing an email, clicking Remove once, dragging a file over them).
class ScreenPreview {
  public:
    using Tab = ActivationComponent::Tab;
    static void show(LicenseController& c, const View& v) {
        c.started_ = true; // shown on the desktop, the screens would start it otherwise
        c.view_ = v;
        c.sendSynchronousChangeMessage();
    }
    static void typeEmail(ActivationComponent& s, const juce::String& email) {
        s.email_.setText(email, false);
        s.refresh();
    }
    static void askRemove(ActivationComponent& s) {
        s.removeClicked();
        // The sheet opens with the focus on Cancel; drawn here without a window to hold it.
        s.skin_->setFocusVisible(true);
        s.sheet_.previewFocus = &s.sheet_.cancelButton();
    }
    static void dragFile(ActivationComponent& s) {
        s.dropping_ = true;
        s.refresh();
    }
    static void pickTab(ActivationComponent& s, ActivationComponent::Tab tab) {
        for (std::size_t i = 0; i < s.tabKinds_.size(); ++i) {
            if (s.tabKinds_[i] == tab) {
                s.tabs_.select(static_cast<int>(i));
            }
        }
        s.refresh();
    }
    static void typeSerial(ActivationComponent& s, const juce::String& serial) {
        s.serial_.setText(serial, false);
        s.refresh();
    }
    /// Activate clicked, its answer not back yet.
    static void activating(ActivationComponent& s, LicenseController& c) {
        typeSerial(s, "AGW-7K2QD-PL9VX-31NMA-HH8RZ");
        s.pending_ = &s.activate_;
        c.view_.busy = true;
        c.sendSynchronousChangeMessage();
    }
    static void requestSaved(ActivationComponent& s, LicenseController& c) {
        c.view_.last = {Outcome::Kind::Ok, LicenseController::kRequestSaved, {}};
        c.view_.lastAction = Action::OfflineRequest;
        c.sendSynchronousChangeMessage();
        pickTab(s, ActivationComponent::Tab::Offline);
    }
    /// "Use a different serial" (or a trial's "Activate with your serial") clicked: at once,
    /// where triggerClick() would post the click for after the picture.
    static void otherSerial(ActivationComponent& s) { s.otherSerial_.onClick(); }
    /// The serial field as the keyboard reached it: its ring drawn.
    static void focusSerial(ActivationComponent& s) {
        s.skin_->setFocusVisible(true);
        s.previewFocus_ = &s.serial_;
        s.repaint();
    }
};

void showMadeUpView(LicenseController& controller, const View& view) {
    ScreenPreview::show(controller, view);
}

} // namespace detail
namespace {

constexpr std::int64_t kDay = 86'400;

Claims previewClaims(std::int64_t now, bool trial) {
    Claims c;
    c.valid = true;
    c.code = "VALID";
    c.sub = "lic_01jpreview0000000000000000";
    c.iat = c.validatedAt = now - 3'600;
    c.exp = now + 30 * kDay;
    c.trial = trial;
    c.trialUntil = trial ? now + 9 * kDay + 3'600 : 0;
    if (!trial) {
        c.customerName = "Ana Player";
        c.customerEmail = "ana@example.com";
    }
    return c;
}

void withLicence(View& v, LicenseState state, bool trial = false) {
    v.snapshot.state = state;
    v.claims = previewClaims(v.nowUnix, trial);
    v.licenseId = v.claims->sub;
}

void withUpdate(View& v) {
    UpdateCheck u;
    u.kind = UpdateCheck::Kind::Available;
    u.update = UpdateOffer{"1.4.0", "", Installer{"art_preview", "Plugin-1.4.0.pkg", 100, ""}};
    u.downloadUrl = "https://example.com/downloads";
    v.update = u;
}

/// A state: how its View differs from an unlicensed computer's, and what a person did.
struct PreviewState {
    const char* name;
    std::function<void(View&)> view;
    std::function<void(ActivationComponent&, LicenseController&)> act;
};

using Tab = ScreenPreview::Tab;

const std::vector<PreviewState>& previewStates() {
    static const std::vector<PreviewState> states{
        {"unlicensed", [](View&) {},
         [](ActivationComponent& s, LicenseController&) { ScreenPreview::focusSerial(s); }},
        {"trial-tab", [](View&) {},
         [](ActivationComponent& s, LicenseController&) { ScreenPreview::pickTab(s, Tab::Trial); }},
        {"unlicensed-email", [](View&) {},
         [](ActivationComponent& s, LicenseController&) {
             ScreenPreview::pickTab(s, Tab::Trial);
             ScreenPreview::typeEmail(s, "you@example.com");
         }},
        {"offline-tab", [](View&) {},
         [](ActivationComponent& s, LicenseController&) {
             ScreenPreview::pickTab(s, Tab::Offline);
         }},
        {"request-saved", [](View&) {}, ScreenPreview::requestSaved},
        {"refused",
         [](View& v) {
             v.last = {Outcome::Kind::Refused, "NOT_FOUND", {}};
             v.lastAction = Action::Activate;
             v.lastAtUnix = v.nowUnix;
         },
         [](ActivationComponent& s, LicenseController&) {
             ScreenPreview::typeSerial(s, "AGW-7K2QD-PL0VX-31NMA-HH8RZ");
         }},
        {"activating", [](View&) {}, ScreenPreview::activating},
        {"working", [](View& v) { v.busy = true; }, {}},
        {"sign-in",
         [](View& v) {
             v.signIn = AccountSignIn{"KQ7-4MX", "https://example.com/activate",
                                      "https://example.com/activate?code=KQ7-4MX", v.nowUnix + 600};
         },
         {}},
        {"drop-file", [](View&) {},
         [](ActivationComponent& s, LicenseController&) { ScreenPreview::dragFile(s); }},
        {"trial", [](View& v) { withLicence(v, LicenseState::Trial, true); }, {}},
        {"trial-serial", [](View& v) { withLicence(v, LicenseState::Trial, true); },
         [](ActivationComponent& s, LicenseController&) { ScreenPreview::otherSerial(s); }},
        {"licensed",
         [](View& v) {
             withLicence(v, LicenseState::Licensed);
             v.last = {Outcome::Kind::Ok, "VALID", {}};
             v.lastAction = Action::Check;
             v.lastAtUnix = v.nowUnix;
         },
         {}},
        {"update",
         [](View& v) {
             withLicence(v, LicenseState::Licensed);
             withUpdate(v);
         },
         {}},
        {"downloading",
         [](View& v) {
             withLicence(v, LicenseState::Licensed);
             withUpdate(v);
             v.download.phase = DownloadView::Phase::Downloading;
             v.download.version = "1.4.0";
             v.download.received = 42;
             v.download.size = 100;
         },
         {}},
        {"remove", [](View& v) { withLicence(v, LicenseState::Licensed); },
         [](ActivationComponent& s, LicenseController&) { ScreenPreview::askRemove(s); }},
        {"notice",
         [](View& v) {
             withLicence(v, LicenseState::Licensed);
             v.notices = 1;
         },
         {}},
        {"floating",
         [](View& v) {
             withLicence(v, LicenseState::FloatingLeased);
             v.claims->leaseUntil = v.nowUnix + 900;
         },
         {}},
        {"no-seat", [](View& v) { withLicence(v, LicenseState::FloatingLeaseLost); }, {}},
        {"seat-given-back",
         [](View& v) {
             withLicence(v, LicenseState::FloatingLeaseLost);
             v.seatGivenBack = true;
         },
         {}},
        {"offline", [](View& v) { withLicence(v, LicenseState::GracePeriod); }, {}},
        {"expired",
         [](View& v) {
             withLicence(v, LicenseState::Expired);
             v.claims->exp = v.nowUnix - kDay;
         },
         {}},
        {"trial-ended",
         [](View& v) {
             withLicence(v, LicenseState::Expired, true);
             v.claims->valid = false;
             v.claims->trialUntil = v.claims->exp = v.nowUnix - kDay;
         },
         {}},
        {"subscription-lapsed",
         [](View& v) {
             withLicence(v, LicenseState::Expired);
             v.claims->subscription = true;
             v.claims->exp = v.nowUnix - kDay;
         },
         {}},
        {"trial-offline",
         [](View& v) {
             withLicence(v, LicenseState::Expired, true);
             v.claims->exp = v.nowUnix - kDay;
         },
         {}},
        {"clock-behind",
         [](View& v) {
             withLicence(v, LicenseState::Expired);
             v.clockBehind = true;
         },
         {}},
        {"revoked", [](View& v) { withLicence(v, LicenseState::Revoked); }, {}},
        {"other-serial", [](View& v) { withLicence(v, LicenseState::Revoked); },
         [](ActivationComponent& s, LicenseController&) { ScreenPreview::otherSerial(s); }},
    };
    return states;
}

bool writePng(juce::Component& c, float scale, const juce::File& file) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, scale);
    file.deleteFile();
    juce::FileOutputStream out(file);
    return out.openedOk() && juce::PNGImageFormat().writeImageToStream(image, out);
}

} // namespace

juce::StringArray screenPreviewStates() {
    juce::StringArray out;
    for (const auto& s : previewStates()) {
        out.add(s.name);
    }
    return out;
}

void forEachScreenState(
    const Branding& branding, const ScreenPreviewOptions& options,
    const std::function<void(const juce::String& state, ActivationComponent& screens)>& visit) {
    JUCE_ASSERT_MESSAGE_THREAD
    auto sizes = options.sizes;
    if (sizes.empty()) {
        sizes = {{ActivationWindow::kWidth, ActivationWindow::kHeight},
                 {ActivationWindow::kMinWidth, ActivationWindow::kMinHeight}};
    }
    const std::int64_t now = juce::Time::currentTimeMillis() / 1000;
    for (const auto& state : previewStates()) {
        for (const auto& [width, height] : sizes) {
            // A controller that never starts: no IO, only the View it is shown.
            LicenseController controller([] { return std::unique_ptr<Backend>(); });
            ActivationComponent screens(controller);
            screens.setPageOpener([](const juce::String&) {});
            screens.setClipboard([](const juce::String&) {});
            screens.setBranding(branding);
            screens.setText(options.text);
            if (options.dress) {
                options.dress(screens);
            }
            screens.setSize(width, height);
            View v;
            v.nowUnix = now;
            v.snapshot.state = LicenseState::Unlicensed;
            v.trialOffered = options.offersTrial;
            v.testMode = isTestBuild(); // as the build's own window says
            v.buyUrl = options.offersBuy ? "https://example.com/buy" : "";
            state.view(v);
            ScreenPreview::show(controller, v);
            if (state.act) {
                state.act(screens, controller);
            }
            visit(state.name, screens);
        }
    }
}

juce::Array<juce::File> previewScreens(const Branding& branding, const juce::File& folder,
                                       const ScreenPreviewOptions& options) {
    folder.createDirectory();
    juce::Array<juce::File> written;
    forEachScreenState(
        branding, options, [&](const juce::String& state, ActivationComponent& screens) {
            const auto file = folder.getChildFile(options.prefix + state + "-" +
                                                  juce::String(screens.getWidth()) + "x" +
                                                  juce::String(screens.getHeight()) + ".png");
            if (writePng(screens, options.scale, file)) {
                written.add(file);
            }
        });
    return written;
}

} // namespace afterglow::juce_adapter
