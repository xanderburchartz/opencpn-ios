// Where an automatic crash report goes (crash_send.mm). crash_report.mm decides whether and
// when; this only carries a finished text.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>

#include <QString>

struct CrashMessage {
  QString id;     // the same at every attempt: the receiver keeps one report per id
  QString title;  // "Crash report: build ..., device, iOS ..."
  QString build;
  QString text;
};

enum class CrashSendResult {
  kSent,       // there, or it was there already
  kOffline,    // no internet: later
  kNoAccount,  // not signed in to iCloud
  kFailed      // anything else: later
};

class CrashSender {
 public:
  virtual ~CrashSender() = default;
  // Once per call, on the main thread. Not after Cancel().
  virtual void Send(const CrashMessage& m, std::function<void(CrashSendResult)> done) = 0;
  virtual void Cancel() = 0;
};

// Null when this build cannot send: no iCloud container in Info.plist (OCPNiOSCrashContainer,
// CMake option OCPNIOS_CRASH_CONTAINER). The app then works as without automatic reports.
CrashSender* ocpnios_CrashSender();
