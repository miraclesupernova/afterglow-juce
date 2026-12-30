// screenModel(): which body, badge and callout a View gets. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {
namespace {

using Tone = ScreenBadge::Tone;
using Span = ScreenLabel::Span;

/// words, with {name} in it given as value in role: the parts around it in the caption's.
std::vector<Span> spansWith(const juce::String& words, const juce::String& name,
                            const juce::String& value, TextRole role) {
    const juce::String token = "{" + name + "}";
    const int at = words.indexOf(token);
    if (at < 0) {
        return {{words, TextRole::Caption}};
    }
    std::vector<Span> out;
    if (at > 0) {
        out.push_back({words.substring(0, at), TextRole::Caption});
    }
    out.push_back({value, role});
    if (const auto rest = words.substring(at + token.length()); rest.isNotEmpty()) {
        out.push_back({rest, TextRole::Caption});
    }
    return out;
}

/// first, then " · " (as format.joined puts it), then second.
std::vector<Span> joined(std::vector<Span> first, const std::vector<Span>& second,
                         const ScreenText& t) {
    if (first.empty()) {
        return second;
    }
    if (second.empty()) {
        return first;
    }
    const juce::String glue = t(Msg::FormatJoined, {{"first", ""}, {"second", ""}});
    first.push_back({glue, TextRole::Caption});
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

std::vector<Span> errorSpans(const View& v, const char* otherwise, const ScreenText& t) {
    const std::string code = v.claims && !v.claims->code.empty() && v.claims->code != "VALID"
                                 ? v.claims->code
                                 : std::string(otherwise);
    return spansWith(t(Msg::CalloutErrorCode), "code", juce::String(code), TextRole::Mono);
}

ScreenCallout expiredCallout(const View& v, std::int64_t now, const ScreenText& t,
                             const juce::String& product, bool& otherSerial) {
    ScreenCallout c{Tone::Warn, Icon::Clock, {}, {}};
    const auto licence = licenceSpans(juce::String(v.licenseId), t);
    // Whatever made it expire, the plugin can't play: another serial, signing in and the
    // licence files stay a step away, a computer that never goes online among them.
    otherSerial = true;
    if (v.clockBehind) {
        c.text = t(Msg::CalloutClockBehind);
        return c;
    }
    // The token ran out unchecked because the server refuses this build, not the licence:
    // renewing or buying would change nothing.
    if (!v.serviceProblem.empty() && v.claims && v.claims->valid) {
        c.icon = Icon::Warn;
        c.text = t(detail::serviceWords(v.serviceProblem).callout,
                   {{"product", product}, {"code", juce::String(v.serviceProblem)}});
        c.caption = licence;
        return c;
    }
    if (v.trialAwaitsConnection(now)) {
        c.icon = Icon::WifiOff;
        c.text = t(Msg::CalloutTrialOffline);
        c.caption = licence;
        return c;
    }
    if (v.claims && v.claims->trial) {
        c.text = t(Msg::CalloutTrialEnded);
        return c;
    }
    if (v.isSubscription()) {
        c.text = v.graceUntilUnix() > 0 ? t(Msg::CalloutSubscriptionEnded,
                                            {{"date", formatDate(v.graceUntilUnix(), t)}})
                                        : t(Msg::CalloutSubscriptionLapsed);
    } else {
        c.text = t(Msg::CalloutExpired);
    }
    c.caption = joined(licence, errorSpans(v, "EXPIRED", t), t);
    return c;
}

ScreenCallout problemCallout(const View& v, std::int64_t now, const ScreenText& t,
                             const juce::String& product, bool& otherSerial) {
    const auto licence = licenceSpans(juce::String(v.licenseId), t);
    switch (v.snapshot.state) {
    case LicenseState::GracePeriod: {
        ScreenCallout c{Tone::Info, Icon::WifiOff, {}, {}};
        c.text = v.claims ? t(Msg::CalloutGraceUntil,
                              {{"product", product}, {"date", formatDate(v.claims->exp, t)}})
                          : t(Msg::CalloutGrace, {{"product", product}});
        if (!v.serviceProblem.empty() && v.claims) { // online, and refused: no connection helps
            c.tone = Tone::Warn;
            c.icon = Icon::Warn;
            c.text = t(detail::serviceWords(v.serviceProblem).calloutUntil,
                       {{"product", product},
                        {"code", juce::String(v.serviceProblem)},
                        {"date", formatDate(v.claims->exp, t)}});
        }
        if (v.claims && v.claims->validatedAt > 0) {
            c.caption = {{t(Msg::DetailsLastChecked,
                            {{"date_time", formatDateTime(v.claims->validatedAt, t)}}),
                          TextRole::Caption}};
        }
        return c;
    }
    case LicenseState::Revoked:
        otherSerial = true;
        return {Tone::Bad, Icon::XCircle, t(Msg::CalloutRevoked),
                joined(licence, errorSpans(v, "REVOKED", t), t)};
    case LicenseState::FloatingLeaseLost:
        otherSerial = true; // a new session can't play without a seat
        return {Tone::Warn, Icon::Users,
                t(v.seatGivenBack ? Msg::CalloutSeatGivenBack : Msg::CalloutNoSeat),
                joined(licence,
                       {{detailsLine(v, now, t).upToFirstOccurrenceOf("\n", false, false),
                         TextRole::Caption}},
                       t)};
    case LicenseState::Expired:
        return expiredCallout(v, now, t, product, otherSerial);
    case LicenseState::Loading:
    case LicenseState::Unlicensed:
    case LicenseState::Trial:
    case LicenseState::Licensed:
    case LicenseState::FloatingLeased:
        break;
    }
    return {};
}

ScreenBadge badgeFor(const View& v, std::int64_t now) {
    switch (v.snapshot.state) {
    case LicenseState::Loading:
        return {Tone::Info, Icon::Empty, true};
    case LicenseState::Unlicensed:
        return {};
    case LicenseState::Licensed:
    case LicenseState::FloatingLeased:
        return {Tone::Ok, Icon::Check, false};
    case LicenseState::Trial:
        return {Tone::Info, Icon::Clock, false};
    case LicenseState::GracePeriod: // it plays; the warning is for a server that refuses it
        return {!v.serviceProblem.empty() && v.claims ? Tone::Warn : Tone::Info, Icon::WifiOff,
                false};
    case LicenseState::Expired:
        return {Tone::Warn, v.trialAwaitsConnection(now) ? Icon::WifiOff : Icon::Clock, false};
    case LicenseState::Revoked:
        return {Tone::Bad, Icon::XCircle, false};
    case LicenseState::FloatingLeaseLost:
        return {Tone::Warn, Icon::Users, false};
    }
    return {};
}

} // namespace

juce::String shortLicenceId(const juce::String& id) {
    if (id.length() <= 14) {
        return id;
    }
    return id.substring(0, 7) + juce::String::fromUTF8("\xE2\x80\xA6") +
           id.substring(id.length() - 4);
}

std::vector<Span> licenceSpans(const juce::String& id, const ScreenText& t) {
    if (id.isEmpty()) {
        return {};
    }
    return spansWith(t(Msg::DetailsLicence), "id", shortLicenceId(id), TextRole::Mono);
}

ScreenModel screenModel(const View& v, std::int64_t now, const ScreenText& t,
                        const juce::String& product, bool enteringSerial) {
    ScreenModel m;
    m.product = product;
    m.badge = badgeFor(v, now);
    m.light = v.snapshot.state == LicenseState::Loading ? Tone::Plain : m.badge.tone;
    if (v.migrating) {
        m.badge = {Tone::Info, Icon::Empty, true};
    }
    if (v.signIn) {
        m.body = ScreenBody::SignIn;
        m.light = Tone::Info;
        m.badge = {Tone::Info, Icon::Empty, true};
        return m;
    }
    switch (v.snapshot.state) {
    case LicenseState::Loading:
    case LicenseState::Unlicensed:
        m.body = ScreenBody::Tabs;
        return m;
    case LicenseState::Trial: // "Activate with your serial" goes to the tabs
        m.body = enteringSerial ? ScreenBody::Tabs : ScreenBody::Card;
        return m;
    case LicenseState::Licensed:
    case LicenseState::FloatingLeased:
        m.body = ScreenBody::Card;
        return m;
    case LicenseState::GracePeriod:
    case LicenseState::Expired:
    case LicenseState::Revoked:
    case LicenseState::FloatingLeaseLost:
        break;
    }
    m.callout = problemCallout(v, now, t, product, m.offersOtherSerial);
    m.body = m.offersOtherSerial && enteringSerial ? ScreenBody::Tabs : ScreenBody::Problem;
    return m;
}

} // namespace afterglow::juce_adapter::detail
