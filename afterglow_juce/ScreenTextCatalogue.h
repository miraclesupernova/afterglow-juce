/// @file ScreenTextCatalogue.h
/// Every message the activation screens show: X(name, ID, English). The ID is what a
/// translation overrides; it is never renamed, nor reused for another meaning. Placeholders
/// are {lower_case} names, filled by the screens. Included by ScreenText.h only.
#pragma once

// clang-format off
#define AFTERGLOW_SCREEN_TEXT(X) \
    X(Month1, "month.1", "Jan") \
    X(Month2, "month.2", "Feb") \
    X(Month3, "month.3", "Mar") \
    X(Month4, "month.4", "Apr") \
    X(Month5, "month.5", "May") \
    X(Month6, "month.6", "Jun") \
    X(Month7, "month.7", "Jul") \
    X(Month8, "month.8", "Aug") \
    X(Month9, "month.9", "Sep") \
    X(Month10, "month.10", "Oct") \
    X(Month11, "month.11", "Nov") \
    X(Month12, "month.12", "Dec") \
    X(FormatDate, "format.date", "{day} {month} {year}") \
    X(FormatTime, "format.time", "{hour}:{minute}") \
    X(FormatDateTime, "format.date_time", "{date} {time}") \
    X(FormatThen, "format.then", "{first} {second}") \
    X(DaysLeftOne, "days_left.one", "1 day left") \
    X(DaysLeftOther, "days_left.other", "{days} days left") \
    X(HeadlineMigrating, "headline.migrating", "Looking for an earlier licence...") \
    X(HeadlineLoading, "headline.loading", "Checking your licence...") \
    X(HeadlineSigningIn, "headline.signing_in", "Signing in") \
    X(HeadlineUnlicensed, "headline.unlicensed", "Not activated on this computer") \
    X(HeadlineTrialDays, "headline.trial_days", "Trial: {days_left}") \
    X(HeadlineTrial, "headline.trial", "Trial") \
    X(HeadlineLicensed, "headline.licensed", "Licensed") \
    X(HeadlineGraceUntil, "headline.grace_until", "Offline until {date}") \
    X(HeadlineGrace, "headline.grace", "Working offline") \
    X(HeadlineClockBehind, "headline.clock_behind", "This computer's clock is behind") \
    X(HeadlineTrialEnded, "headline.trial_ended", "Your trial has ended") \
    X(HeadlineTrialOffline, "headline.trial_offline", "Your trial needs a connection") \
    X(HeadlineSubscriptionLapsed, "headline.subscription_lapsed", "Your subscription has lapsed") \
    X(HeadlineExpired, "headline.expired", "Your licence has expired") \
    X(HeadlineRevoked, "headline.revoked", "Revoked") \
    X(HeadlineFloating, "headline.floating", "Licensed: using a shared seat") \
    X(HeadlineSeatGivenBack, "headline.seat_given_back", "Seat given back") \
    X(HeadlineNoSeat, "headline.no_seat", "No seat free") \
    X(OutcomeUnreachable, "outcome.unreachable", "Couldn't reach the licence server. Check your connection and try again.") \
    X(OutcomeNotSaved, "outcome.not_saved", "Activated, but the licence file couldn't be saved yet. It will be retried.") \
    X(OutcomeReleaseNotSaved, "outcome.release_not_saved", "The seat is free, but the licence file couldn't be updated. Check that the plugin can write to its licence folder.") \
    X(OutcomeStopped, "outcome.stopped", "Something went wrong and licensing has stopped. Quit your DAW and open it again.") \
    X(OutcomeSeatStillHeld, "outcome.seat_still_held", "Removed here, but this computer may still be using a seat. To free it, activate here again, then remove it again.") \
    X(OutcomeRequestSaved, "outcome.request_saved", "Request saved. On a computer that's online, open the seller's activation page with your serial and this file, then load the licence file you get here.") \
    X(OutcomeAccessDenied, "outcome.access_denied", "The request was denied in the browser. Nothing changed.") \
    X(OutcomeNotTrusted, "outcome.not_trusted", "The licence server's answer couldn't be verified. Install the latest version of the plugin and try again, or contact the seller.") \
    X(OutcomeGrantExpired, "outcome.grant_expired", "The code expired before it was approved. Choose Sign in with your account to get a new one.") \
    X(OutcomeFileInvalid, "outcome.file_invalid", "That licence file doesn't answer this computer's latest request. Make a new request file and try again.") \
    X(OutcomeNoRequest, "outcome.no_request", "Save a request file first: the licence file must answer it.") \
    X(OutcomePreferenceNotSaved, "outcome.preference_not_saved", "That setting couldn't be saved on this computer. Check the folder's permissions.") \
    X(OutcomeRequestNotWritten, "outcome.request_not_written", "The request file couldn't be saved there. Choose another folder.") \
    X(OutcomeFileNotRead, "outcome.file_not_read", "That file couldn't be read as a licence file.") \
    X(OutcomeNotFound, "outcome.not_found", "That serial wasn't found. Check it and try again.") \
    X(OutcomeTooManyActivations, "outcome.too_many_activations", "This licence is active on its maximum number of computers. Deactivate one, then try again.") \
    X(OutcomeNoSeats, "outcome.no_seats", "Every seat of this licence is in use. Try again when one is free.") \
    X(OutcomeTrialUsed, "outcome.trial_used", "The trial on this computer has already been used.") \
    X(OutcomeLicenseHeld, "outcome.license_held", "This computer already has a licence for this plugin, and a trial would replace it. If the licence has ended, renew it and check again.") \
    X(OutcomeExpired, "outcome.expired", "This licence has expired.") \
    X(OutcomeRevoked, "outcome.revoked", "This licence is suspended or revoked. Please contact the seller.") \
    X(OutcomeNotActivated, "outcome.not_activated", "This computer is no longer activated. Enter your serial again.") \
    X(OutcomeBorrowedSeatHeld, "outcome.borrowed_seat_held", "This computer holds a borrowed seat until the borrow ends; the seller can free it sooner.") \
    X(OutcomeDeactivationLimit, "outcome.deactivation_limit", "You've used this month's deactivations for this licence. You can deactivate again next month, or the seller can deactivate it for you.") \
    X(OutcomeOfflineFileHoldsSeat,"outcome.offline_file_holds_seat", "This computer was activated with an offline licence file; only the seller can free its seat before the file ends.") \
    X(OutcomeBorrowingNotAllowed, "outcome.borrowing_not_allowed", "This licence doesn't allow borrowing a seat to use offline.") \
    X(OutcomeRateLimited, "outcome.rate_limited", "Too many attempts. Wait a minute, then try again.") \
    X(OutcomeNoDeviceId, "outcome.no_device_id", "This computer's ID can't be read, so it can't be activated. Please contact the seller.") \
    X(OutcomeBadConfig, "outcome.bad_config", "This build of the plugin is misconfigured (BAD_CONFIG). Please contact the seller.") \
    X(OutcomeUnreadable, "outcome.unreadable", "The saved licence couldn't be read. Activate again to replace it.") \
    X(OutcomeNoLicense, "outcome.no_license", "There is no licence on this computer to do that with.") \
    X(OutcomeEmailInvalid, "outcome.email_invalid", "That email address doesn't look right. Correct it, or leave it empty.") \
    X(OutcomeNotFloating, "outcome.not_floating", "This licence has no floating seats to take or give back.") \
    X(OutcomeOfflineNotAllowed, "outcome.offline_not_allowed", "This licence doesn't allow activating a computer that is offline.") \
    X(OutcomeRequestRefused, "outcome.request_refused", "The licence server didn't accept the request ({code}). Install the latest version of the plugin, or contact the seller.") \
    X(OutcomeBuildRefused, "outcome.build_refused", "The licence server doesn't accept this copy of the plugin ({code}). Install the latest version, or contact the seller.") \
    X(OutcomeUpgradeRequired, "outcome.upgrade_required", "This version of the plugin is too old for the licence server. Install the latest version, then try again.") \
    X(OutcomeServerTrouble, "outcome.server_trouble", "The licence server can't answer right now. Try again in a few minutes.") \
    X(OutcomeOther, "outcome.other", "Something went wrong ({code}). Please try again, or contact the seller.") \
    X(OutcomeNoCode, "outcome.no_code", "no code") \
    X(ResultBorrowedSeatHeldUntil, "result.borrowed_seat_held_until", "This computer holds a borrowed seat until {date_time}; the seller can free it sooner.") \
    X(ResultDeactivationLimitUntil, "result.deactivation_limit_until", "You've used this month's deactivations for this licence. You can deactivate again from {date_time}, or the seller can deactivate it for you.") \
    X(ResultNoTrial, "result.no_trial", "No trial is available for this plugin.") \
    X(ResultStillExpired, "result.still_expired", "Checked with the licence server at {time}: it has still expired. After renewing, check again.") \
    X(ResultCheckedSeat, "result.checked_seat", "Checked with the licence server at {time}: your seat is renewed.") \
    X(ResultChecked, "result.checked", "Checked with the licence server at {time}: your licence is active.") \
    X(ResultLeased, "result.leased", "You have a seat. It goes back to the pool when you close the plugin.") \
    X(ResultReleasedEarly, "result.released_early", "Given back early: others can use the seat from {date_time}, when the borrow would have ended.") \
    X(ResultReleased, "result.released", "Others can use the seat now.") \
    X(ResultBorrowedUntil, "result.borrowed_until", "Borrowed until {date_time}: the seat stays on this computer, even offline.") \
    X(ResultBorrowed, "result.borrowed", "Borrowed.") \
    X(ResultBorrowNotSaved, "result.borrow_not_saved", "Borrowed, but not saved on this computer yet. Stay online and keep the plugin open: it tries again.") \
    X(ResultRemoved, "result.removed", "Removed from this computer. To use it here again, enter your serial or sign in with your account.") \
    X(ResultMigrated, "result.migrated", "Your licence from the earlier version was carried over.") \
    X(ResultBetaOn, "result.beta_on", "You'll be offered beta versions too.") \
    X(ResultBetaOff, "result.beta_off", "You'll be offered stable versions only.") \
    X(ResultUpdateSkipped, "result.update_skipped", "Version {version} won't be offered again on this computer.") \
    X(SubscriptionOwned, "subscription.owned", "Yours for good: every payment is made.") \
    X(SubscriptionPaidUntil, "subscription.paid_until", "Subscription paid until {date}.") \
    X(SubscriptionDueUntil, "subscription.due_until", "Subscription payment due: works until {date}.") \
    X(SubscriptionDue, "subscription.due", "Subscription payment due: renew to keep using it.") \
    X(DetailsBorrowedUntil, "details.borrowed_until", "Borrowed until {date_time}: works offline until then.") \
    X(DetailsSeatRenews, "details.seat_renews", "Your seat renews while the plugin is open, and goes back to the pool when you close it.") \
    X(DetailsBorrowHeld, "details.borrow_held", "Until the borrow ends, only the seller can remove it from this computer.") \
    X(DetailsRetrying, "details.retrying", "Retrying on its own; choose Take a seat to try now.") \
    X(DetailsGivenBackUntil, "details.given_back_until", "Given back early: others can use the seat from {date_time}. Until then only the seller can remove it from this computer; choose Take a seat to use it here again.") \
    X(DetailsStaysSetUp, "details.stays_set_up", "This computer stays set up: choose Take a seat to use it again.") \
    X(DetailsOfflineFile, "details.offline_file", "Activated by licence file: works until {date}.") \
    X(DetailsLastChecked, "details.last_checked", "Last checked {date_time}.") \
    X(DetailsTrialEnds, "details.trial_ends", "Your trial ends on {date}.") \
    X(DetailsLicence, "details.licence", "Licence {id}") \
    X(DetailsBuildRefused, "details.build_refused", "Your licence can't be checked: the licence server doesn't accept this copy of the plugin ({code}). Install the latest version, or contact the seller.") \
    X(DetailsUpgradeRequired, "details.upgrade_required", "Your licence can't be checked: this version of the plugin is too old. Install the latest version.") \
    X(DetailsNotTrusted, "details.not_trusted", "Your licence can't be checked: the licence server's answer couldn't be verified. Install the latest version, or contact the seller.") \
    X(UpdateAvailable, "update.available", "Version {version} is available.") \
    X(UpdateDownload, "update.download", "Download {version}") \
    X(UpdateFromSeller, "update.from_seller", "Version {version} is available from the seller.") \
    X(UpdateBuy, "update.buy", "Buy to update") \
    X(UpdateNotCovered, "update.not_covered", "Version {version} is out; your licence's updates ended before it.") \
    X(UpdateSeeUpgrade, "update.see_upgrade", "See upgrade") \
    X(UpdateAsking, "update.asking", "Getting version {version}...") \
    X(UpdateDownloading, "update.downloading", "Downloading version {version}: {percent}%") \
    X(UpdateSaved, "update.saved", "Version {version} is in {folder} as \"{file}\". Quit your DAW, then open it to install.") \
    X(UpdateGone, "update.gone", "Version {version} was downloaded, but it's no longer in {folder}. Download it again?") \
    X(UpdateFailed, "update.failed", "Version {version} didn't download. Try again, or get it from the download page.") \
    X(UpdateNotSaved, "update.not_saved", "Version {version} couldn't be saved in {folder}. Get it from the download page.") \
    X(UpdateDownloadPage, "update.download_page", "Open download page") \
    X(UpdateSkip, "update.skip", "Skip this version") \
    X(UpdateShowFile, "update.show_file", "Show file") \
    X(ButtonActivate, "button.activate", "Activate") \
    X(ButtonTrial, "button.trial", "Start trial") \
    X(ButtonBuy, "button.buy", "Buy") \
    X(ButtonRenew, "button.renew", "Renew") \
    X(ButtonCheck, "button.check", "Check now") \
    X(ButtonRemove, "button.remove", "Remove from this computer") \
    X(ButtonGiveBack, "button.release", "Give seat back") \
    X(ButtonLease, "button.lease", "Take a seat") \
    X(ButtonBorrow, "button.borrow", "Borrow for 7 days") \
    X(ButtonSaveRequest, "button.save_request", "Save request file...") \
    X(ButtonLoadFile, "button.load_file", "Load licence file...") \
    X(ButtonSignIn, "button.sign_in", "Sign in with your account") \
    X(ButtonOpenPage, "button.open_page", "Open the page again") \
    X(ButtonCopyLink, "button.copy_link", "Copy link") \
    X(ButtonCancel, "button.cancel", "Cancel") \
    X(ButtonCopyDiagnostics, "button.copy_diagnostics", "Copy diagnostics") \
    X(ButtonBeta, "button.beta", "Offer me beta versions") \
    X(FieldSerial, "field.serial", "Serial, e.g. AGW-XXXXX-XXXXX-XXXXX-XXXXX") \
    X(FieldEmail, "field.email", "Email for the trial (optional)") \
    X(ButtonNews, "button.news", "Also email me news and offers") \
    X(ChooserSaveRequest, "chooser.save_request", "Save the device request") \
    X(ChooserLoadFile, "chooser.load_file", "Load the licence file") \
    X(MessageLinkCopied, "message.link_copied", "Link copied. Open it in a browser, on this computer or another.") \
    X(MessageDiagnosticsCopied, "message.diagnostics_copied", "Copied. Paste it into your message to support.") \
    X(MessageDropFile, "message.drop_file", "Drop to load the licence file") \
    X(MessageSignInHint, "message.sign_in_hint", "Approve this computer in your browser, signed in with the email you bought with. Check that the page shows this code.") \
    X(BadgeTestMode, "badge.test_mode", "Test mode") \
    X(BadgePoweredBy, "badge.powered_by", "Powered by {afterglow}") \
    X(NoticeChanged, "notice.changed", "Your licence changed: {headline}. Plugins already open keep working until they are reloaded.") \
    X(CaptionActivate, "caption.activate", "Activate this computer") \
    X(CaptionTrial, "caption.trial", "Free trial") \
    X(CaptionOffline, "caption.offline", "Offline activation") \
    X(CaptionUpdates, "caption.updates", "Updates") \
    X(HintDropFile, "hint.drop_file", "or drop a licence file here") \
    X(FormatDayMonth, "format.day_month", "{day} {month}") \
    X(FormatJoined, "format.joined", "{first} \xC2\xB7 {second}") \
    X(EyebrowProductVersion, "eyebrow.product_version", "{product} \xC2\xB7 version {version}") \
    X(EyebrowVersion, "eyebrow.version", "Version {version}") \
    X(ProductUnnamed, "product.unnamed", "This plugin") \
    X(WindowTitle, "window.title", "{product} licence") \
    X(TabActivate, "tab.activate", "Activate") \
    X(TabTrial, "tab.trial", "Free trial") \
    X(TabOffline, "tab.offline", "Offline") \
    X(TabsTitle, "tabs.title", "Ways to activate") \
    X(HintSerial, "hint.serial", "Your serial is in your order email.") \
    X(HintCut, "hint.cut", "That is too long: only the first {count} characters are here.") \
    X(HintActivating, "hint.activating", "Checking with the licence server.") \
    X(ButtonActivating, "button.activating", "Activating...") \
    X(DividerOr, "divider.or", "or") \
    X(ErrorSerialRefused, "error.serial_refused", "That serial wasn't accepted. Check it against your order email, or copy the diagnostics for support.") \
    X(StepSaveRequest, "step.save_request", "Save a request file and take it to a computer that's online.") \
    X(StepLoadFile, "step.load_file", "Load the licence file you get back.") \
    X(MessageDropFileHint, "message.drop_file_hint", "{product} checks the file, then activates this computer.") \
    X(SignInWaiting, "sign_in.waiting", "Waiting for approval") \
    X(CardLicensedTo, "card.licensed_to", "Licensed to {holder}") \
    X(LinkAlreadyBought, "link.already_bought", "Already bought?") \
    X(LinkActivateSerial, "link.activate_serial", "Activate with your serial") \
    X(LinkHaveAnother, "link.have_another", "Have another serial?") \
    X(ButtonBack, "button.back", "Back") \
    X(ButtonOtherSerial, "button.other_serial", "Use a different serial") \
    X(ButtonRemoveConfirm, "button.remove_confirm", "Remove") \
    X(SheetRemoveTitle, "sheet.remove_title", "Remove from this computer?") \
    X(SheetRemoveBody, "sheet.remove_body", "{product} stops working here and the seat is freed for another computer. You can activate it again later.") \
    X(CalloutGraceUntil, "callout.grace_until", "{product} works offline for now. Connect this computer to the internet before {date} so it can check your licence.") \
    X(CalloutGrace, "callout.grace", "{product} works offline for now. Connect this computer to the internet so it can check your licence.") \
    X(CalloutExpired, "callout.expired", "Your licence has ended. Renew it to use it on this computer again.") \
    X(CalloutSubscriptionEnded, "callout.subscription_ended", "Your subscription ended on {date}. Renew it to use it on this computer again.") \
    X(CalloutSubscriptionLapsed, "callout.subscription_lapsed", "Your subscription has lapsed. Renew it to use it on this computer again.") \
    X(CalloutTrialEnded, "callout.trial_ended", "Your trial has ended. Buy a licence to keep using it on this computer.") \
    X(CalloutTrialOffline, "callout.trial_offline", "Your trial goes on once this computer checks in. Connect it to the internet, then choose Check now.") \
    X(CalloutClockBehind, "callout.clock_behind", "This computer's date and time are behind. Set them right, or connect to the internet once, then choose Check now.") \
    X(CalloutRevoked, "callout.revoked", "This licence was suspended or revoked and no longer works on this computer. If you think this is a mistake, copy the diagnostics and contact support.") \
    X(CalloutNoSeat, "callout.no_seat", "All the seats on this licence are in use on other computers. Remove it from one of them, or buy another seat.") \
    X(CalloutSeatGivenBack, "callout.seat_given_back", "This computer gave its seat back. Choose Take a seat to use it here again.") \
    X(CalloutErrorCode, "callout.error_code", "Error {code}") \
    X(CalloutBuildRefusedUntil, "callout.build_refused_until", "{product} can't check your licence: the licence server doesn't accept this copy of the plugin ({code}). It works until {date}. Install the latest version, or contact the seller.") \
    X(CalloutBuildRefused, "callout.build_refused", "{product} couldn't check your licence: the licence server doesn't accept this copy of the plugin ({code}). Install the latest version, or contact the seller.") \
    X(CalloutUpgradeRequiredUntil, "callout.upgrade_required_until", "{product} can't check your licence: this version is too old. It works until {date}. Install the latest version.") \
    X(CalloutUpgradeRequired, "callout.upgrade_required", "{product} couldn't check your licence: this version is too old. Install the latest version.") \
    X(CalloutNotTrustedUntil, "callout.not_trusted_until", "{product} can't check your licence: the licence server's answer couldn't be verified. It works until {date}. Install the latest version, or contact the seller.") \
    X(CalloutNotTrusted, "callout.not_trusted", "{product} couldn't check your licence: the licence server's answer couldn't be verified. Install the latest version, or contact the seller.") \
    X(FeedbackWindowTitle, "feedback.window_title", "{product} feedback") \
    X(FeedbackTitle, "feedback.title", "Send feedback") \
    X(FeedbackNotSentTitle, "feedback.not_sent_title", "Not sent yet") \
    X(FeedbackSentTitle, "feedback.sent_title", "Message sent") \
    X(FeedbackKinds, "feedback.kinds", "What your message is about") \
    X(FeedbackBug, "feedback.bug", "Something's wrong") \
    X(FeedbackIdea, "feedback.idea", "I have an idea") \
    X(FeedbackMessage, "feedback.message", "Your message") \
    X(FeedbackBugHint, "feedback.bug_hint", "What happened, and what did you expect instead? If you can make it happen again, say how.") \
    X(FeedbackIdeaHint, "feedback.idea_hint", "What would you like to be able to do, and when would it help you?") \
    X(FeedbackLeft, "feedback.left", "Characters left: {count}") \
    X(FeedbackOver, "feedback.over", "Too long. Characters over: {count}") \
    X(FeedbackEmail, "feedback.email", "Your email (optional)") \
    X(FeedbackEmailWhy, "feedback.email_why", "Only to answer you.") \
    X(FeedbackSentWith, "feedback.sent_with", "Sent with your message:\n{details}") \
    X(FeedbackSend, "feedback.send", "Send") \
    X(FeedbackTryAgain, "feedback.try_again", "Try again") \
    X(FeedbackSending, "feedback.sending", "Sending...") \
    X(FeedbackRetrying, "feedback.retrying", "Retrying...") \
    X(FeedbackKeepsSending, "feedback.keeps_sending", "You can close this: it goes on sending.") \
    X(FeedbackUnreachable, "feedback.unreachable", "It didn't get through. Your message is still here: check the connection, then try again.") \
    X(FeedbackTooMany, "feedback.too_many", "This can't be sent just now. Your message is still here: try again a little later.") \
    X(FeedbackUnavailable, "feedback.unavailable", "Messages can't be sent from this plugin at the moment. Yours is still here.") \
    X(FeedbackBadEmail, "feedback.bad_email", "That address doesn't look right. Correct it, or leave it empty.") \
    X(FeedbackBadMessage, "feedback.bad_message", "Something in that message can't be sent. Try it as plain text.") \
    X(FeedbackEmailInstead, "feedback.email_instead", "Write an email instead") \
    X(FeedbackCopy, "feedback.copy", "Copy your message") \
    X(FeedbackEmailCopied, "feedback.email_copied", "Your message is copied: paste it into an email to {email}.") \
    X(FeedbackCopied, "feedback.copied", "Your message is copied.") \
    X(FeedbackThanksBug, "feedback.thanks_bug", "Thank you for telling us") \
    X(FeedbackThanksIdea, "feedback.thanks_idea", "Thank you for the idea") \
    X(FeedbackThanks, "feedback.thanks", "It's with the people who make {product}.") \
    X(FeedbackThanksReply, "feedback.thanks_reply", "It's with the people who make {product}. If they have a question, they'll write to {email}.") \
    X(FeedbackDone, "feedback.done", "Done") \
    X(FeedbackAnother, "feedback.another", "Write another")
// clang-format on
