// Version of the app as TestFlight shows it, and copying it (Settings > About and Repair,
// About OpenCPN). Read from the bundle, so it is right for every build.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>

#include <QString>

#include <wx/intl.h>

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

namespace {
QString Info(NSString* key) {
  id v = [[NSBundle mainBundle] objectForInfoDictionaryKey:key];
  return [v isKindOfClass:[NSString class]] ? QString::fromNSString((NSString*)v) : QString();
}
// By the app's language (the translation of "Settings" did not say so on an iPad).
bool Dutch() {
  const wxLocale* l = wxGetLocale();
  return l && l->GetCanonicalName().StartsWith("nl");
}
}  // namespace

// "5.14.2 (build 10)": CFBundleShortVersionString and CFBundleVersion.
QString ocpnios_AppVersionLine() {
  const QString v = Info(@"CFBundleShortVersionString");
  const QString b = Info(@"CFBundleVersion");
  if (b.isEmpty()) return v;
  return QString("%1 (build %2)").arg(v, b);
}

// "iOS port 1a2b3c4 · OpenCPN 5.14.2": the commit of this repository the build came from
// (Info.plist OCPNiOSCommit, written by the build) and the OpenCPN version it is based on.
QString ocpnios_PortLine() {
  const QString commit = Info(@"OCPNiOSCommit");
  const QString port = QString::fromUtf8(ocpnios_Tr("iOS port", "iOS-port").utf8_str().data());
  QString s = commit.isEmpty() ? port : port + " " + commit;
  return s + QString::fromUtf8(" · OpenCPN ") + Info(@"CFBundleShortVersionString");
}

void ocpnios_CopyText(const QString& text) {
  [UIPasteboard generalPasteboard].string = text.toNSString();
}

// The clipboard. Only reading its text makes iOS ask the user, when another app or device
// copied it; hasStrings does not (OCI-166). The text is kept until something else is
// copied, so that one Paste asks once.
bool ocpnios_ClipboardHasText() { return [UIPasteboard generalPasteboard].hasStrings; }

wxString ocpnios_ClipboardText() {
  static NSInteger s_count = -1;
  static wxString s_text;
  UIPasteboard* pb = [UIPasteboard generalPasteboard];
  if (pb.changeCount == s_count && !s_text.empty()) return s_text;
  NSString* t = pb.string;
  s_text = t ? wxString::FromUTF8(t.UTF8String) : wxString();
  // OpenCPN's XML parser takes a text without a line end at its end for an error.
  if (!s_text.empty() && !s_text.EndsWith("\n")) s_text += "\n";
  s_count = pb.changeCount;
  return s_text;
}

// A web page in the browser (a plugin's manual, Settings > Plugins).
#include <wx/string.h>

void ocpnios_OpenUrl(const wxString& url) {
  NSURL* u = [NSURL URLWithString:[NSString stringWithUTF8String:url.utf8_str().data()]];
  if (u) [[UIApplication sharedApplication] openURL:u options:@{} completionHandler:nil];
}
