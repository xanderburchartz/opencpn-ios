// Crash report after a restart (build 13.2; Xander, 5 Dec 2026: "variant 1").
//
// A TestFlight tester's crashes came without any context: Apple gives the stack, not what
// the user did. So the app keeps, on disk, the last 50 actions (menu, toolbar, button,
// window opened or closed, colour scheme, foreground and background, text size,
// orientation, memory warning), and at the next start after an unexpected stop it offers
// a report in an iOS sheet: Share, Open as GitHub issue, Not now. Or, after one question at
// the start (OCI-215), reports go to the developer by themselves (crash_send.mm): only in a
// build that can send, and only after OK; the switch is in Settings > About and Repair.
// Without that consent nothing is sent without the user's tap.
//
// How a stop is known:
//  - a signal (SIGSEGV, SIGABRT, ...): our handler writes the signal and the raw return
//    addresses to signal.txt, puts the previous handler back and returns: a fault then
//    happens again at the same instruction, so Apple's own report (EXC_BAD_ACCESS with the
//    stack at the fault) is the same as without us; SIGABRT and signals sent by software
//    (kill, raise: the thread stopped just after a system call) are
//    raised again;
//  - the "running" flag: written while the app is active, removed when it goes inactive
//    or to the background. Still there at the next start: the app was ended in the
//    foreground without a signal (memory, watchdog, a hang). Not after an update (other
//    build) or a restart of the device (other boot time). In the simulator only with
//    OCPNIOS_CRASHREPORT_UNCLEAN=1: test scripts end the app with simctl terminate all
//    the time;
//  - MetricKit (MXCrashDiagnostic, MXHangDiagnostic): Apple's own diagnosis, delivered
//    at the next start or later. A crash diagnosis of the same build joins a report without
//    one (the open report or one in the queue) when it has the same signal and first app
//    frame as our handler saw, or, for a report without a signal, when its payload period
//    holds the report's time; any other crash gets a report of its own. At most three
//    reports wait behind the open one; further stops are only counted. Each diagnosis is
//    used once (fingerprint of its stack and metadata in seen.txt), also when MetricKit
//    delivers it again.
// After any answer the report is not offered again; MetricKit crashes from before that
// start are then not offered either.
//
// Files: Library/Application Support/ocpnios-crash/ (crumbs.txt, running, signal.txt,
// pending.json, queue.json, answered.txt, seen.txt, mx-*.json). No positions, file names or personal data: the
// crumbs are short labels of the interface, the device is its model identifier.
//
// Test (own tests only, OCPNIOS_TEST_CONFIG=1): write segv, segv2, raise, kill, abort, exception,
// mx or mxlate into Documents/ocpnios_test_crash; mx reads Documents/ocpnios_test_mx.json as a MetricKit
// payload. "deliver" tries a waiting report again, "text" writes it to
// Documents/ocpnios_test_report.txt. OCPNIOS_NO_CRASHREPORT=1 or OCPNIOS_TEST_SCREEN: no sheet (the report waits).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <MetricKit/MetricKit.h>
#import <UIKit/UIKit.h>

#include <TargetConditionals.h>
#include <dirent.h>
#include <dispatch/dispatch.h>
#include <vector>
#include <sys/sysctl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <sys/ucontext.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include <QApplication>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QEvent>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QScreen>
#include <QStringList>
#include <QSet>
#include <QTimeZone>
#include <QTimer>
#include <QUuid>
#include <QWidget>

#include <wx/app.h>
#include <wx/button.h>
#include <wx/event.h>
#include <wx/eventfilter.h>
#include <wx/log.h>
#include <wx/intl.h>
#include <wx/menu.h>
#include <wx/stockitem.h>
#include <wx/string.h>
#include <wx/window.h>

#include "color_scheme.h"
#include "crash_report.h"
#include "crash_send.h"

#if __has_feature(objc_arc)
#error "crash_report.mm assumes manual reference counting (no ARC)"
#endif

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp
void ocpnios_StyleAlert(UIAlertController* alert);    // alert_ios.mm

namespace {

const int kMaxCrumbs = 50;
const char* const kIssueUrl = "https://github.com/xanderburchartz/opencpn-ios/issues/new";

QString g_dir;                 // the folder, with a trailing slash
char g_signalPath[1024];       // for the signal handler: no allocation there
char g_imageLine[256];         // "image opencpn load 0x... uuid ..."
QStringList g_crumbs;          // "2026-12-05T08:10:02Z text"
QDateTime g_sessionStart;      // this start, UTC
QStringList g_prevCrumbs;      // the crumbs as found at this start
bool g_started = false;        // ocpnios_CrashReportStart ran

// ---- small helpers --------------------------------------------------------------------

QString Info(NSString* key) {
  id v = [[NSBundle mainBundle] objectForInfoDictionaryKey:key];
  return [v isKindOfClass:[NSString class]] ? QString::fromNSString((NSString*)v) : QString();
}

QString Build() {
  return QString("%1 (%2)").arg(Info(@"CFBundleShortVersionString"), Info(@"CFBundleVersion"));
}

QString DeviceModel() {
#if TARGET_OS_SIMULATOR
  if (const char* m = std::getenv("SIMULATOR_MODEL_IDENTIFIER")) return QString(m) + " (simulator)";
#endif
  struct utsname u;
  if (uname(&u) == 0) return QString::fromLatin1(u.machine);
  return "?";
}

QString IsoNow() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODate); }

// Plain C file calls, no QFile or QDir: Early() runs inside the QApplication constructor,
// and QDir there crashed the first start on an iPad simulator (a pure virtual call in
// Qt's file engine handlers, still being set up).
bool ReadAll(const QString& path, QByteArray* out) {
  FILE* f = std::fopen(path.toUtf8().constData(), "rb");
  if (!f) return false;
  out->clear();
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out->append(buf, static_cast<qsizetype>(n));
  std::fclose(f);
  return true;
}

// Written whole or not at all: a crash while writing leaves the old file.
void WriteAtomic(const QString& path, const QByteArray& data) {
  const QByteArray tmp = (path + ".tmp").toUtf8();
  FILE* f = std::fopen(tmp.constData(), "wb");
  if (!f) return;
  std::fwrite(data.constData(), 1, static_cast<size_t>(data.size()), f);
  std::fclose(f);
  std::rename(tmp.constData(), path.toUtf8().constData());
}

void RemoveFile(const QString& path) { ::unlink(path.toUtf8().constData()); }

QString HomeDocuments() {
  NSArray* d = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
  return d.count ? QString::fromNSString(d.firstObject) : QString();
}

bool EnvIs(const char* name, const char* value) {
  const char* v = std::getenv(name);
  return v && std::strcmp(v, value) == 0;
}

// A label of the interface, short and without anything of the user's: text after " - "
// or ": " (a route name, a file) goes, and so do quoted parts, paths, file names and
// numbers with a decimal point or a degree sign.
QString Sanitize(QString s) {
  s.remove('&');
  s = s.simplified();
  for (const char* sep : {" - ", ": ", " \xe2\x80\x94 ", " \xe2\x80\x93 "}) {
    const int i = s.indexOf(QString::fromUtf8(sep));
    if (i > 0) s = s.left(i);
  }
  static const QRegularExpression quoted(QStringLiteral("([\"'\u2018\u201c\u00ab]).*?([\"'\u2019\u201d\u00bb])"));
  s.replace(quoted, QStringLiteral("\u2026"));
  QStringList keep;
  static const QRegularExpression fileLike(QStringLiteral("\\w\\.[A-Za-z0-9]{2,5}$"));
  static const QRegularExpression number(QStringLiteral("\\d[.,\u00b0']|[\u00b0']\\d|\\d{4,}"));
  for (const QString& t : s.split(' ', Qt::SkipEmptyParts)) {
    if (t.contains('/') || t.contains('\\') || t.contains('@') || fileLike.match(t).hasMatch() ||
        number.match(t).hasMatch())
      keep << QStringLiteral("\u2026");
    else
      keep << t;
  }
  s = keep.join(' ');
  if (s.size() > 48) s = s.left(47) + QStringLiteral("\u2026");
  return s;
}

// ---- crumbs -----------------------------------------------------------------------------

// Written on a serial queue of its own, in order: a tap does not wait for the disk.
dispatch_queue_t CrumbQueue() {
  static dispatch_queue_t q = dispatch_queue_create("ocpnios.crumbs", DISPATCH_QUEUE_SERIAL);
  return q;
}

void SaveCrumbs() {
  if (g_dir.isEmpty()) return;
  const QString path = g_dir + "crumbs.txt";
  const QByteArray data = g_crumbs.join('\n').toUtf8() + '\n';
  dispatch_async(CrumbQueue(), ^{
    WriteAtomic(path, data);
  });
}

// Main thread only: g_crumbs has no lock.
void AddCrumb(const QString& text) {
  Q_ASSERT([NSThread isMainThread]);
  if (text.isEmpty() || g_dir.isEmpty()) return;
  const QString t = IsoNow();
  // The same action again right after: counted on its line, not a new line.
  if (!g_crumbs.isEmpty()) {
    QString& last = g_crumbs.last();
    const int sp = last.indexOf(' ');
    QString prev = last.mid(sp + 1);
    int n = 1;
    static const QRegularExpression times(QStringLiteral("^(.*) \\(x(\\d+)\\)$"));
    const auto m = times.match(prev);
    if (m.hasMatch()) {
      prev = m.captured(1);
      n = m.captured(2).toInt();
    }
    if (prev == text) {
      last = t + ' ' + text + QString(" (x%1)").arg(n + 1);
      SaveCrumbs();
      return;
    }
  }
  g_crumbs << (t + ' ' + text);
  while (g_crumbs.size() > kMaxCrumbs) g_crumbs.removeFirst();
  SaveCrumbs();
}

// ---- what may be in a report --------------------------------------------------------------

// Every text of the interface in this language, as Sanitize writes it: the originals and the
// translations of all catalogues in the app. A label that is not one of them can be a name the
// user gave (a route, a boat, a chart) and stays out of the report.
const QSet<QString>& InterfaceTexts() {
  static QSet<QString> texts;
  static QString forLang;
  const wxLocale* l = wxGetLocale();
  const QString lang = l ? QString::fromUtf8(l->GetCanonicalName().utf8_str().data()) : QString("en");
  if (forLang == lang) return texts;
  forLang = lang;
  texts.clear();
  // Windows named after the app.
  texts << "opencpn";
  const QString root = QString::fromNSString(NSBundle.mainBundle.resourcePath) + "/SharedSupport/locale/";
  // Dutch for the originals, which every catalogue has; English has no catalogue of its own.
  QStringList langs = {"nl", lang, lang.section('_', 0, 0)};
  langs.removeDuplicates();
  for (const QString& lg : langs) {
    const QString dir = root + lg + "/LC_MESSAGES/";
    DIR* d = opendir(dir.toUtf8().constData());
    if (!d) continue;
    while (dirent* e = readdir(d)) {
      QByteArray mo;
      const QString name = QString::fromUtf8(e->d_name);
      if (!name.endsWith(".mo") || !ReadAll(dir + name, &mo)) continue;
      // A gettext catalogue: magic, revision, count, offsets of the two tables of
      // (length, offset). Little endian, as msgfmt writes it here.
      auto u32 = [&mo](qsizetype at) -> quint32 {
        if (at < 0 || at + 4 > mo.size()) return 0;
        quint32 v;
        std::memcpy(&v, mo.constData() + at, 4);
        return v;
      };
      if (u32(0) != 0x950412de) continue;
      const quint32 n = u32(8);
      for (const quint32 table : {u32(12), u32(16)}) {
        if (table == u32(16) && lg == "nl" && !lang.startsWith("nl")) continue;
        for (quint32 i = 0; i < n; i++) {
          const qsizetype len = u32(qsizetype(table) + 8 * qsizetype(i)), off = u32(qsizetype(table) + 8 * qsizetype(i) + 4);
          if (!len || len > 200 || off + len > mo.size()) continue;
          QByteArray t = mo.mid(off, len);
          if (const auto ctx = t.indexOf('\4'); ctx >= 0) t = t.mid(ctx + 1);
          for (const QByteArray& one : t.split('\0')) texts << Sanitize(QString::fromUtf8(one)).toLower();
        }
      }
    }
    closedir(d);
  }
  texts.remove(QString());
  return texts;
}

// "12-05 08:10:02 open: Harbour" -> "12-05 08:10:02 open: (not shown)".
QString SafeCrumb(const QString& line) {
  static const QRegularExpression label(
      QStringLiteral("^(\\S+ \\S+ (?:tool|menu|button|open|close): )(.*?)( \\(x\\d+\\))?$"));
  static const QRegularExpression byNumber(QStringLiteral("^id -?\\d+$"));
  const auto m = label.match(line);
  if (!m.hasMatch() || byNumber.match(m.captured(2)).hasMatch()) return line;
  if (InterfaceTexts().contains(m.captured(2).toLower())) return line;
  return m.captured(1) + "(not shown)" + m.captured(3);
}

// MetricKit's line about the memory at the fault goes on with a table of regions, which can
// name a mapped file (a chart): only its first sentence, and no path.
QString SafeMx(QString line) {
  if (line.startsWith("memory: ") || line.startsWith("termination: ")) {
    line = line.section('\n', 0, 0);
    if (const auto i = line.indexOf("REGION TYPE"); i >= 0) line.truncate(i);
    if (const auto i = line.indexOf('/'); i >= 0) line = line.left(i) + QStringLiteral("\u2026");
  }
  return line.trimmed();
}

// ---- the report -------------------------------------------------------------------------

QString NewId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

// The report in parts, so the GitHub link can leave out stack lines when it gets too long.
struct Report {
  QStringList head;      // app, iOS, device, time, cause
  QStringList crumbs;    // "08:10:02 tool: Route"
  QStringList sigStack;  // from our signal handler
  QStringList mx;        // MetricKit: cause and stack, empty when not (yet) delivered
  QString title;         // for the GitHub issue
  QString id;            // of its own, for the sender
  QString crashTime;     // ISO, UTC
  QStringList mxSeen;    // fingerprints of the MetricKit diagnoses in mx
  QString build;         // CFBundleVersion of the run that stopped
  int sig = 0;           // signal our handler saw, 0 when none
  QString appOffset;     // first frame in the app at that signal, hex offset
  int more = 0;          // further stops after this one, not listed (queue full)
  bool valid = false;

  bool HasMxCrash() const {
    for (const QString& l : mx)
      if (l.startsWith("MetricKit crash")) return true;
    return false;
  }

  // The one place that makes the text: for the sheet, GitHub and the sender alike. No
  // position, route or chart may be in it (InterfaceTexts).
  QString Text(int stackLines = 1000, int crumbLines = 1000) const {
    QStringList out;
    out << head << "" << "Last actions (UTC):";
    const int c0 = std::max(0, static_cast<int>(crumbs.size()) - crumbLines);
    for (int i = c0; i < crumbs.size(); i++) out << SafeCrumb(crumbs[i]);
    if (crumbs.isEmpty()) out << "(none)";
    if (!sigStack.isEmpty()) {
      out << "" << "Stack (signal handler):";
      for (int i = 0; i < sigStack.size() && i < stackLines; i++) out << sigStack[i];
      if (sigStack.size() > stackLines) out << "(shortened)";
    }
    out << "";
    if (more > 0) out << QString("Further stops after this one: %1").arg(more) << "";
    if (mx.isEmpty()) {
      out << "MetricKit: not yet available";
    } else {
      for (int i = 0; i < mx.size() && i < stackLines + 8; i++) out << SafeMx(mx[i]);
      if (mx.size() > stackLines + 8) out << "(shortened)";
    }
    return out.join('\n');
  }

  QJsonObject Json() const {
    return {{"head", QJsonArray::fromStringList(head)},
            {"crumbs", QJsonArray::fromStringList(crumbs)},
            {"sigStack", QJsonArray::fromStringList(sigStack)},
            {"mx", QJsonArray::fromStringList(mx)},
            {"title", title},
            {"id", id},
            {"crashTime", crashTime},
            {"mxSeen", QJsonArray::fromStringList(mxSeen)},
            {"build", build},
            {"sig", sig},
            {"appOffset", appOffset},
            {"more", more}};
  }
  static Report From(const QJsonObject& o) {
    auto list = [&o](const char* k) {
      QStringList l;
      for (const auto& v : o.value(k).toArray()) l << v.toString();
      return l;
    };
    Report r;
    r.head = list("head");
    r.crumbs = list("crumbs");
    r.sigStack = list("sigStack");
    r.mx = list("mx");
    r.title = o.value("title").toString();
    r.id = o.value("id").toString();
    if (r.id.isEmpty()) r.id = NewId();  // of a build before OCI-215
    r.crashTime = o.value("crashTime").toString();
    r.mxSeen = list("mxSeen");
    r.build = o.value("build").toString();
    r.sig = o.value("sig").toInt();
    r.appOffset = o.value("appOffset").toString();
    r.more = o.value("more").toInt();
    r.valid = !r.head.isEmpty();
    return r;
  }
};

Report g_pending;
QList<Report> g_queue;  // further reports, offered one after the other

void SavePending() {
  if (g_pending.valid)
    WriteAtomic(g_dir + "pending.json", QJsonDocument(g_pending.Json()).toJson());
}

// Behind the open report wait at most three; a later stop only adds to the count of the
// last one.
void Enqueue(const Report& r) {
  if (g_queue.size() < 3)
    g_queue << r;
  else
    g_queue.last().more += 1 + r.more;
}

void SaveQueue() {
  if (g_queue.isEmpty()) {
    RemoveFile(g_dir + "queue.json");
    return;
  }
  QJsonArray a;
  for (const Report& r : g_queue) a << r.Json();
  WriteAtomic(g_dir + "queue.json", QJsonDocument(a).toJson());
}

// "2026-12-05T08:10:02Z tool: Route" -> "08:10:02 tool: Route", the last 50.
QStringList CrumbsForReport(const QStringList& stored) {
  QStringList out;
  for (const QString& c : stored) {
    const int sp = c.indexOf(' ');
    if (sp < 0) continue;
    const QDateTime t = QDateTime::fromString(c.left(sp), Qt::ISODate);
    out << (t.isValid() ? t.toUTC().toString("MM-dd HH:mm:ss") : c.left(sp)) + ' ' + c.mid(sp + 1);
  }
  return out;
}

Report NewReport(const QString& cause, const QString& when, const QString& build) {
  Report r;
  r.valid = true;
  r.id = NewId();
  r.crashTime = when;
  r.build = build;
  const QString commit = Info(@"OCPNiOSCommit");
  // The build that stopped, which after an update or a late MetricKit delivery is not the
  // one running now.
  const QString now = Info(@"CFBundleVersion");
  QString app = build.isEmpty() ? Build() : QString("build %1").arg(build);
  if (!build.isEmpty() && build != now) app += QString(" (now running %1)").arg(Build());
  else if (!commit.isEmpty()) app += ", iOS port " + commit;
  r.head << "OpenCPN for iOS: unexpected stop"
         << QString("App: %1").arg(app)
         << QString("iOS: %1, device: %2")
                .arg(QString::fromNSString(UIDevice.currentDevice.systemVersion), DeviceModel())
         << QString("Stopped: %1").arg(when.isEmpty() ? "unknown" : when)
         << QString("Cause: %1").arg(cause);
  r.title = QString("Crash report: build %1, %2, iOS %3")
                .arg(build.isEmpty() ? now : build, DeviceModel(),
                     QString::fromNSString(UIDevice.currentDevice.systemVersion));
  r.crumbs = CrumbsForReport(g_prevCrumbs);
  return r;
}

// ---- signal handler ------------------------------------------------------------------------

struct sigaction g_oldActions[32];
const int kSignals[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP};

// Only async-signal-safe calls in the handler: open, write, close, time, sigaction, raise,
// vm_read_overwrite. No snprintf or backtrace_symbols_fd; numbers by hand, addresses raw
// (the image line has the load address, atos or the next start makes offsets of them).
void WriteStr(int fd, const char* s) {
  size_t n = 0;
  while (s[n]) n++;
  (void)!write(fd, s, n);
}

void WriteDec(int fd, long v) {
  char b[24];
  int i = sizeof b;
  b[--i] = 0;
  const bool neg = v < 0;
  unsigned long u = neg ? 0UL - static_cast<unsigned long>(v) : static_cast<unsigned long>(v);
  do {
    b[--i] = static_cast<char>('0' + u % 10);
    u /= 10;
  } while (u && i > 1);
  if (neg) b[--i] = '-';
  WriteStr(fd, b + i);
}

void WriteHex(int fd, uintptr_t v) {
  char b[24];
  int i = sizeof b;
  b[--i] = 0;
  do {
    b[--i] = "0123456789abcdef"[v & 15];
    v >>= 4;
  } while (v && i > 2);
  b[--i] = 'x';
  b[--i] = '0';
  WriteStr(fd, b + i);
}

// Sent by software rather than a fault of the thread itself. On Darwin si_code does not
// tell (raise, kill and pthread_kill give 0, 1 or 2, not SI_USER). A thread stopped just
// after a system call does (raise, pthread_kill, kill to itself: "svc #0x80" before the
// pc). si_pid is a second hint at most: the kernel probably leaves it 0 for a fault, but
// it was 0 for kill to itself in the simulator too.
bool SentBySoftware(const siginfo_t* info, uintptr_t pc) {
  if (info && info->si_pid != 0) return true;
#if defined(__arm64__)
  uint32_t insn = 0;
  vm_size_t got = 0;
  if (pc >= 4 && vm_read_overwrite(mach_task_self(), pc - 4, sizeof insn, reinterpret_cast<vm_address_t>(&insn),
                                   &got) == KERN_SUCCESS &&
      got == sizeof insn && insn == 0xD4001001u)  // svc #0x80
    return true;
#endif
  return false;
}

// Only the first signal writes signal.txt: another thread can fault while this one is
// still writing (the signals are blocked only in this thread). That other thread can also
// end the process before signal.txt is complete; Early() reads what is there.
volatile int g_inHandler = 0;

void OnSignal(int sig, siginfo_t* info, void* ctx) {
  uintptr_t faultPc = 0;
  if (const auto* uc = static_cast<const ucontext_t*>(ctx); uc && uc->uc_mcontext) {
#if defined(__arm64__)
    faultPc = __darwin_arm_thread_state64_get_pc(uc->uc_mcontext->__ss);
#else
    faultPc = uc->uc_mcontext->__ss.__rip;
#endif
  }
  const bool software = SentBySoftware(info, faultPc);
  const int fd = __sync_lock_test_and_set(&g_inHandler, 1) == 0
                     ? open(g_signalPath, O_WRONLY | O_CREAT | O_TRUNC, 0644)
                     : -1;
  if (fd >= 0) {
    WriteStr(fd, "signal ");
    WriteDec(fd, sig);
    WriteStr(fd, "\ncode ");
    WriteDec(fd, info ? info->si_code : -1);
    WriteStr(fd, " pid ");
    WriteDec(fd, info ? info->si_pid : -1);
    WriteStr(fd, software ? " software" : " fault");
    WriteStr(fd, "\ntime ");
    WriteDec(fd, static_cast<long>(time(nullptr)));
    WriteStr(fd, "\n");
    WriteStr(fd, g_imageLine);
    // The interrupted thread's own stack, from the registers at the fault: backtrace()
    // from the handler's stack stopped after the faulting frame (simulator, 5 Dec 2026).
    uintptr_t frames[64];
    int n = 0;
    const auto* uc = static_cast<const ucontext_t*>(ctx);
    if (uc && uc->uc_mcontext) {
      const auto& ss = uc->uc_mcontext->__ss;
#if defined(__arm64__)
      uintptr_t pc = __darwin_arm_thread_state64_get_pc(ss);
      uintptr_t lr = __darwin_arm_thread_state64_get_lr(ss);
      uintptr_t fp = __darwin_arm_thread_state64_get_fp(ss);
#else
      uintptr_t pc = ss.__rip, lr = 0, fp = ss.__rbp;
#endif
      frames[n++] = pc;
      if (lr) frames[n++] = lr & 0x0000000fffffffffULL;
      // Read with vm_read_overwrite, which fails instead of faulting: Qt runs main() on a
      // stack of its own on iOS, outside the thread's bounds, so those cannot be the check.
      bool first = true;
      while (n < 64 && fp && (fp & 7) == 0) {
        uintptr_t pair[2] = {0, 0};
        vm_size_t got = 0;
        if (vm_read_overwrite(mach_task_self(), fp, sizeof pair, reinterpret_cast<vm_address_t>(pair),
                              &got) != KERN_SUCCESS ||
            got != sizeof pair)
          break;
        const uintptr_t next = pair[0];
        const uintptr_t ret = pair[1] & 0x0000000fffffffffULL;  // without the pointer signature
        // At the fault the first saved return address is usually the lr already taken.
        if (!(first && ret == frames[n - 1]) && ret) frames[n++] = ret;
        first = false;
        if (next <= fp || next - fp > 16 * 1024 * 1024) break;
        fp = next;
      }
    }
    for (int i = 0; i < n; i++) {
      WriteStr(fd, "frame ");
      WriteHex(fd, frames[i]);
      WriteStr(fd, "\n");
    }
    close(fd);
  }
  // The previous handler back (or the default), then return: a fault (SIGSEGV, SIGBUS,
  // SIGILL, SIGFPE, SIGTRAP) happens again at the same instruction, now handled as without
  // us, so Apple's report keeps the exception type and the stack at the fault. SIGABRT
  // (abort) and any signal sent by software do not come back by themselves: raised again;
  // they are blocked in this handler and arrive once it returns.
  sigaction(sig, &g_oldActions[sig], nullptr);
  if (sig == SIGABRT || software) raise(sig);
}

NSUncaughtExceptionHandler* g_oldExceptionHandler = nullptr;

// An Objective-C exception ends in abort() (SIGABRT): keep its name for the report.
void OnException(NSException* e) {
  NSString* line = [NSString stringWithFormat:@"exception %@\n", e.name];
  [line writeToFile:[NSString stringWithUTF8String:(g_dir + "exception.txt").toUtf8().constData()]
         atomically:NO
           encoding:NSUTF8StringEncoding
              error:nil];
  if (g_oldExceptionHandler) g_oldExceptionHandler(e);
}

void InstallHandlers() {
  // The image of the app: with its load address the stack can be symbolicated (atos -l).
  const struct mach_header* h = _dyld_get_image_header(0);
  const char* name = _dyld_get_image_name(0);
  const char* base = name ? std::strrchr(name, '/') : nullptr;
  char uuid[40] = "?";
  unsigned long long textSize = 0;  // __TEXT: return addresses below load + size are ours
  if (h) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(h) + sizeof(struct mach_header_64);
    for (uint32_t i = 0; i < h->ncmds; i++) {
      const auto* lc = reinterpret_cast<const struct load_command*>(p);
      if (lc->cmd == LC_SEGMENT_64) {
        const auto* seg = reinterpret_cast<const struct segment_command_64*>(lc);
        if (std::strncmp(seg->segname, "__TEXT", 16) == 0) textSize = seg->vmsize;
      }
      if (lc->cmd == LC_UUID) {
        const uint8_t* u = reinterpret_cast<const struct uuid_command*>(lc)->uuid;
        std::snprintf(uuid, sizeof uuid,
                      "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                      u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11],
                      u[12], u[13], u[14], u[15]);
      }
      p += lc->cmdsize;
    }
  }
  std::snprintf(g_imageLine, sizeof g_imageLine, "image %s load %p size 0x%llx uuid %s build %s\n",
                base ? base + 1 : "opencpn", static_cast<const void*>(h), textSize, uuid,
                Info(@"CFBundleVersion").toUtf8().constData());
  // A stack overflow needs a stack of its own for the handler. sigaltstack is per thread:
  // this one is for the main thread only; a stack overflow on another thread is not seen
  // by our handler (Apple's report and MetricKit still have it).
  static char altStack[64 * 1024];
  stack_t ss = {};
  ss.ss_sp = altStack;
  ss.ss_size = sizeof altStack;
  sigaltstack(&ss, nullptr);
  // Own tests only: without our handler, to compare Apple's report with and without it.
  const bool noHandler = EnvIs("OCPNIOS_TEST_CONFIG", "1") && EnvIs("OCPNIOS_TEST_NO_SIGNAL_HANDLER", "1");
  for (int sig : kSignals) {
    if (noHandler) break;
    struct sigaction sa = {};
    sa.sa_sigaction = OnSignal;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (int other : kSignals) sigaddset(&sa.sa_mask, other);
    sigaction(sig, &sa, &g_oldActions[sig]);
  }
  g_oldExceptionHandler = NSGetUncaughtExceptionHandler();
  NSSetUncaughtExceptionHandler(&OnException);
}

const char* SignalName(int sig) {
  switch (sig) {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGABRT: return "SIGABRT";
    case SIGILL: return "SIGILL";
    case SIGFPE: return "SIGFPE";
    case SIGTRAP: return "SIGTRAP";
    default: return "signal";
  }
}

// ---- the running flag ------------------------------------------------------------------

// When the device started (kern.boottime), in seconds.
QString BootTime() {
  struct timeval tv = {};
  size_t len = sizeof tv;
  int mib[2] = {CTL_KERN, KERN_BOOTTIME};
  if (sysctl(mib, 2, &tv, &len, nullptr, 0) != 0) return QString();
  return QString::number(static_cast<long long>(tv.tv_sec));
}

void SetRunning(bool on) {
  if (g_dir.isEmpty()) return;
  if (on)
    WriteAtomic(g_dir + "running",
                (Build() + '\n' + g_sessionStart.toString(Qt::ISODate) + '\n' + BootTime() + '\n').toUtf8());
  else
    RemoveFile(g_dir + "running");
}

// ---- MetricKit ---------------------------------------------------------------------------

// The frames of the thread that crashed (or the first thread), one line each.
QStringList StackLines(NSDictionary* tree, int max) {
  QStringList out;
  if (![tree isKindOfClass:[NSDictionary class]]) return out;
  NSArray* stacks = [tree[@"callStacks"] isKindOfClass:[NSArray class]] ? tree[@"callStacks"] : nil;
  NSDictionary* pick = nil;
  for (NSDictionary* s in stacks)
    if ([s isKindOfClass:[NSDictionary class]] && [s[@"threadAttributed"] boolValue]) pick = s;
  if (!pick && stacks.count) pick = stacks.firstObject;
  NSArray* roots = pick[@"callStackRootFrames"];
  int i = 0;
  for (NSDictionary* f in roots) {
    NSDictionary* cur = f;
    while ([cur isKindOfClass:[NSDictionary class]] && i < max) {
      out << QString("%1 %2 + %3 (0x%4)")
                 .arg(i, 2)
                 .arg(QString::fromNSString([cur[@"binaryName"] description] ?: @"?"))
                 .arg([cur[@"offsetIntoBinaryTextSegment"] longLongValue])
                 .arg(QString::number([cur[@"address"] unsignedLongLongValue], 16));
      i++;
      NSArray* sub = cur[@"subFrames"];
      cur = [sub isKindOfClass:[NSArray class]] && sub.count ? sub.firstObject : nil;
    }
  }
  return out;
}

QString Meta(NSDictionary* m, NSString* key) {
  if (![m isKindOfClass:[NSDictionary class]]) return QString();
  id v = m[key];
  if (!v) return QString();
  QString s = QString::fromNSString([v description]);
  if (s.size() > 160) s = s.left(159) + QStringLiteral("\u2026");
  return s;
}

// One crash diagnosis as lines for the report.
QStringList CrashLines(NSDictionary* c) {
  QStringList out;
  NSDictionary* m = c[@"diagnosticMetaData"];
  out << QString("MetricKit crash, build %1, %2, %3")
             .arg(Meta(m, @"appBuildVersion"), Meta(m, @"osVersion"), Meta(m, @"deviceType"));
  QStringList what;
  for (NSString* k in @[ @"exceptionType", @"exceptionCode", @"signal" ])
    if (!Meta(m, k).isEmpty()) what << QString::fromNSString(k) + ' ' + Meta(m, k);
  out << what.join(", ");
  if (!Meta(m, @"terminationReason").isEmpty()) out << "termination: " + Meta(m, @"terminationReason");
  if (!Meta(m, @"virtualMemoryRegionInfo").isEmpty())
    out << "memory: " + Meta(m, @"virtualMemoryRegionInfo");
  out << StackLines(c[@"callStackTree"], 40);
  return out;
}

QStringList HangLines(NSDictionary* h) {
  NSDictionary* m = h[@"diagnosticMetaData"];
  QStringList out;
  out << QString("MetricKit hang %1, build %2").arg(Meta(m, @"hangDuration"), Meta(m, @"appBuildVersion"));
  out << StackLines(h[@"callStackTree"], 15);
  return out;
}

// The same diagnosis delivered again has the same stack and metadata. The stack tree is
// walked with a list of its own, not written as JSON: NSJSONSerialization recurses per level,
// and the tree of a deep stack (a stack overflow, or a hang) overflowed the main thread's
// stack here, a crash while reading a crash report (OCI-108, build 14, 10 Dec 2026).
QString Fingerprint(NSDictionary* d) {
  QCryptographicHash h(QCryptographicHash::Sha256);
  std::vector<id> todo;
  if (id tree = d[@"callStackTree"]) todo.push_back(tree);
  size_t seen = 0;
  while (!todo.empty() && seen < 20000) {
    id o = todo.back();
    todo.pop_back();
    seen++;
    if ([o isKindOfClass:[NSArray class]]) {
      h.addData("[");
      for (id c in [(NSArray*)o reverseObjectEnumerator]) todo.push_back(c);
    } else if ([o isKindOfClass:[NSDictionary class]]) {
      NSDictionary* dict = o;
      for (NSString* k in [dict.allKeys sortedArrayUsingSelector:@selector(compare:)]) {
        id v = dict[k];
        if ([v isKindOfClass:[NSArray class]] || [v isKindOfClass:[NSDictionary class]]) {
          todo.push_back(v);
        } else {
          h.addData(QString::fromNSString([NSString stringWithFormat:@"%@=%@;", k, v]).toUtf8());
        }
      }
    }
  }
  if (NSDictionary* meta = d[@"diagnosticMetaData"]; [meta isKindOfClass:[NSDictionary class]])
    if (NSData* json = [NSJSONSerialization dataWithJSONObject:meta
                                                       options:NSJSONWritingSortedKeys
                                                         error:nil])
      h.addData(QByteArray::fromNSData(json));
  return QString::fromLatin1(h.result().toHex().left(16));
}

// Fingerprints of the diagnoses used, the last 200 (seen.txt).
QStringList& Seen() {
  static QStringList seen;
  static bool read = false;
  if (!read) {
    read = true;
    QByteArray data;
    if (ReadAll(g_dir + "seen.txt", &data)) seen = QString::fromUtf8(data).split('\n', Qt::SkipEmptyParts);
  }
  return seen;
}
bool SeenBefore(const QString& fp) {
  if (fp.isEmpty() || Seen().contains(fp)) return true;
  Seen() << fp;
  while (Seen().size() > 200) Seen().removeFirst();
  WriteAtomic(g_dir + "seen.txt", Seen().join('\n').toUtf8() + '\n');
  return false;
}

// The signal number of a diagnosis (MetricKit gives a number; a name is read as well).
int MxSignal(NSDictionary* meta) {
  const QString v = Meta(meta, @"signal");
  bool ok = false;
  const int n = v.toInt(&ok);
  if (ok) return n;
  static const QHash<QString, int> names = {{"SIGSEGV", SIGSEGV}, {"SIGBUS", SIGBUS}, {"SIGABRT", SIGABRT},
                                            {"SIGILL", SIGILL},   {"SIGFPE", SIGFPE}, {"SIGTRAP", SIGTRAP}};
  return names.value(v.section(' ', 0, 0), 0);
}

// The offset of the first frame in the app on the crashed thread, hex, as our handler's.
QString MxAppOffset(NSDictionary* tree) {
  if (![tree isKindOfClass:[NSDictionary class]]) return QString();
  NSArray* stacks = [tree[@"callStacks"] isKindOfClass:[NSArray class]] ? tree[@"callStacks"] : nil;
  NSDictionary* pick = nil;
  for (NSDictionary* st in stacks)
    if ([st isKindOfClass:[NSDictionary class]] && [st[@"threadAttributed"] boolValue]) pick = st;
  if (!pick && stacks.count) pick = stacks.firstObject;
  NSArray* roots = [pick isKindOfClass:[NSDictionary class]] ? pick[@"callStackRootFrames"] : nil;
  NSDictionary* cur = [roots isKindOfClass:[NSArray class]] && roots.count ? roots.firstObject : nil;
  const QString app = QString::fromNSString(NSBundle.mainBundle.executablePath.lastPathComponent ?: @"");
  for (int i = 0; [cur isKindOfClass:[NSDictionary class]] && i < 200; i++) {
    if (QString::fromNSString([cur[@"binaryName"] description] ?: @"") == app)
      return QString::number([cur[@"offsetIntoBinaryTextSegment"] unsignedLongLongValue], 16);
    NSArray* sub = cur[@"subFrames"];
    cur = [sub isKindOfClass:[NSArray class]] && sub.count ? sub.firstObject : nil;
  }
  return QString();
}

// A crash diagnosis of this report's stop: same build, and the same signal and first app
// frame as our handler saw. A report without a signal (ended in the foreground) has only
// its time: in a payload whose period holds it, with an hour's margin. That period can be
// around the delivery rather than the crash, so content goes first.
bool Fits(const QString& build, int sig, const QString& appOffset, const QString& crashTime, NSDictionary* diag,
          const QDateTime& begin, const QDateTime& end) {
  NSDictionary* meta = [diag[@"diagnosticMetaData"] isKindOfClass:[NSDictionary class]] ? diag[@"diagnosticMetaData"] : nil;
  if (!meta || build.isEmpty() || Meta(meta, @"appBuildVersion") != build) return false;
  if (sig != 0) {
    if (MxSignal(meta) != sig) return false;
    NSDictionary* tree = [diag[@"callStackTree"] isKindOfClass:[NSDictionary class]] ? diag[@"callStackTree"] : nil;
    const QString off = MxAppOffset(tree);
    if (!appOffset.isEmpty() && !off.isEmpty()) return off == appOffset;
    // Without a frame on one side the signal alone says too little: the time as well.
  }
  QString t = crashTime;
  if (t.startsWith("after ")) t = t.mid(6);
  const QDateTime when = QDateTime::fromString(t, Qt::ISODate);
  if (!when.isValid() || !begin.isValid() || !end.isValid()) return false;
  return when >= begin.addSecs(-3600) && when <= end.addSecs(3600);
}

// A report answered or sent (answered.txt, the last 20): start of that run, its time and build.
struct LastAnswer {
  QDateTime at;
  QString crashTime, build, appOffset;
  int sig = 0;
};
// Newest first, five lines each.
std::vector<LastAnswer> ReadAnswers() {
  QByteArray data;
  ReadAll(g_dir + "answered.txt", &data);
  const QStringList l = QString::fromUtf8(data).split('\n');
  std::vector<LastAnswer> all;
  for (int i = 0; i + 4 < l.size(); i += 5) {
    LastAnswer a;
    a.at = QDateTime::fromString(l[i].trimmed(), Qt::ISODate);
    a.crashTime = l[i + 1].trimmed();
    a.build = l[i + 2].trimmed();
    a.sig = l[i + 3].trimmed().toInt();
    a.appOffset = l[i + 4].trimmed();
    all.push_back(a);
  }
  return all;
}

void ShowSheetSoon();
void UpdateSheet();

void KeepPayload(NSDictionary* payload, const QDateTime& end) {
  // Kept on disk too (the last five), for the next report or by hand from the container.
  QStringList old;
  if (DIR* d = opendir(g_dir.toUtf8().constData())) {
    while (dirent* e = readdir(d)) {
      const QString n = QString::fromUtf8(e->d_name);
      if (n.startsWith("mx-") && n.endsWith(".json")) old << n;
    }
    closedir(d);
  }
  old.sort();
  for (int i = 0; i + 4 < old.size(); i++) RemoveFile(g_dir + old[i]);
  NSData* json = [NSJSONSerialization dataWithJSONObject:payload options:0 error:nil];
  if (json)
    WriteAtomic(g_dir + "mx-" + end.toString("yyyyMMdd-HHmmss") + ".json", QByteArray::fromNSData(json));
}

void OnMxPayload(NSDictionary* payload, const QDateTime& begin, const QDateTime& end) {
  NSArray* crashes = [payload[@"crashDiagnostics"] isKindOfClass:[NSArray class]] ? payload[@"crashDiagnostics"] : @[];
  NSArray* hangs = [payload[@"hangDiagnostics"] isKindOfClass:[NSArray class]] ? payload[@"hangDiagnostics"] : @[];
  if (!crashes.count && !hangs.count) return;
  KeepPayload(payload, end);
  wxLogMessage("ocpnios crash report: MetricKit payload %s .. %s, %d crash, %d hang",
               begin.toString(Qt::ISODate).toUtf8().constData(), end.toString(Qt::ISODate).toUtf8().constData(),
               int(crashes.count), int(hangs.count));
  const std::vector<LastAnswer> answers = ReadAnswers();
  bool changed = false, added = false, queued = false;
  for (NSDictionary* c in crashes) {
    if (![c isKindOfClass:[NSDictionary class]]) continue;
    const QString fp = Fingerprint(c);
    if (SeenBefore(fp)) continue;
    NSDictionary* meta = c[@"diagnosticMetaData"];
    // Apple's diagnosis of the stop in a report: the open one or one in the queue, one crash
    // diagnosis per report.
    auto fits = [&](const Report& r) {
      return r.valid && !r.HasMxCrash() && Fits(r.build, r.sig, r.appOffset, r.crashTime, c, begin, end);
    };
    Report* into = fits(g_pending) ? &g_pending : nullptr;
    for (int i = 0; !into && i < g_queue.size(); i++)
      if (fits(g_queue[i])) into = &g_queue[i];
    if (into) {
      into->mx << CrashLines(c);
      into->mxSeen << fp;
      (into == &g_pending ? changed : queued) = true;
      continue;
    }
    // The stop of a report already answered, or a crash from before that answer.
    if (std::any_of(answers.begin(), answers.end(), [&](const LastAnswer& a) {
          return Fits(a.build, a.sig, a.appOffset, a.crashTime, c, begin, end);
        }))
      continue;
    if (!answers.empty() && answers[0].at.isValid() && end.isValid() && end < answers[0].at) continue;
    // A crash only MetricKit saw (in the background, or not matched): a report of its own.
    Report r = NewReport("crash reported by iOS (MetricKit)", end.toString(Qt::ISODate),
                         Meta(meta, @"appBuildVersion"));
    r.mx = CrashLines(c);
    r.mxSeen << fp;
    if (!g_pending.valid) {
      g_pending = r;
      added = true;
    } else {
      Enqueue(r);
      queued = true;
    }
  }
  if (queued) SaveQueue();
  for (NSDictionary* h in hangs) {
    if (![h isKindOfClass:[NSDictionary class]]) continue;
    // A hang alone is no report; it joins only a report without a signal, by time.
    if (!g_pending.valid || g_pending.sig != 0 ||
        !Fits(g_pending.build, 0, QString(), g_pending.crashTime, h, begin, end))
      continue;
    const QString fp = Fingerprint(h);
    if (SeenBefore(fp)) continue;
    g_pending.mx << HangLines(h);
    g_pending.mxSeen << fp;
    changed = true;
  }
  if (changed || added) SavePending();
  if (changed) UpdateSheet();
  if (added) ShowSheetSoon();
}

}  // namespace

@interface OcpnCrashSubscriber : NSObject <MXMetricManagerSubscriber>
@end

@implementation OcpnCrashSubscriber
- (void)didReceiveMetricPayloads:(NSArray<MXMetricPayload*>*)payloads {
}
- (void)didReceiveDiagnosticPayloads:(NSArray<MXDiagnosticPayload*>*)payloads {
  for (MXDiagnosticPayload* p in payloads) {
    NSData* data = p.JSONRepresentation;
    NSDictionary* dict = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
    if (![dict isKindOfClass:[NSDictionary class]]) continue;
    [dict retain];
    const QDateTime begin = QDateTime::fromNSDate(p.timeStampBegin).toUTC();
    const QDateTime end = QDateTime::fromNSDate(p.timeStampEnd).toUTC();
    dispatch_async(dispatch_get_main_queue(), ^{
      OnMxPayload(dict, begin, end);
      [dict release];
    });
  }
}
@end

// ---- the sheet -----------------------------------------------------------------------------

namespace {
NSString* NS(const QString& s) { return s.toNSString(); }
NSString* T(const char* en, const char* nl) {
  return [NSString stringWithUTF8String:ocpnios_Tr(en, nl).utf8_str().data()];
}
UIColor* NightRed() { return [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0 alpha:1]; }

// The new-issue page with title and report filled in. GitHub takes links up to about
// 8 000 characters: fewer stack lines first, then fewer actions.
NSString* IssueUrl() {
  NSString* url = nil;
  NSMutableCharacterSet* allowed = [[[NSCharacterSet URLQueryAllowedCharacterSet] mutableCopy] autorelease];
  [allowed removeCharactersInString:@"&+=?#"];
  NSString* title = [NS(g_pending.title) stringByAddingPercentEncodingWithAllowedCharacters:allowed];
  const int stackSteps[] = {1000, 30, 20, 12, 8, 4, 0};
  const int crumbSteps[] = {1000, 30, 20, 10, 5};
  for (int c : crumbSteps) {
    for (int st : stackSteps) {
      QString body = "```\n" + g_pending.Text(st, c) + "\n```\n";
      if (st < 1000 || c < 1000) body += "\nShortened for the link; the full report is under Share.\n";
      NSString* enc = [NS(body) stringByAddingPercentEncodingWithAllowedCharacters:allowed];
      url = [NSString stringWithFormat:@"%s?title=%@&body=%@", kIssueUrl, title, enc];
      if (url.length <= 8000) return url;
    }
  }
  return url;
}

void Answered(const char* how);
}  // namespace

@class OcpnCrashReportController;
namespace {
void SheetGone(OcpnCrashReportController* c);
}  // namespace

@interface OcpnCrashReportController : UIViewController <UIAdaptivePresentationControllerDelegate>
@property(nonatomic, retain) UILabel* intro;
@property(nonatomic, retain) UITextView* report;
@property(nonatomic, retain) UIButton* share;
@property(nonatomic, retain) UIButton* github;
@property(nonatomic, retain) UILabel* note;
- (void)applyLook;
- (void)setReportText:(NSString*)text;
- (void)doShare;
- (void)notNow;
@end

@implementation OcpnCrashReportController

- (void)dealloc {
  self.intro = nil;
  self.report = nil;
  self.share = nil;
  self.github = nil;
  self.note = nil;
  [super dealloc];
}

- (UIButton*)buttonWithTitle:(NSString*)title symbol:(NSString*)symbol action:(SEL)action {
  UIButtonConfiguration* c = nil;
  if (@available(iOS 26.0, *)) c = [UIButtonConfiguration glassButtonConfiguration];
  else c = [UIButtonConfiguration grayButtonConfiguration];
  c.title = title;
  c.image = [UIImage systemImageNamed:symbol];
  c.imagePadding = 8;
  c.cornerStyle = UIButtonConfigurationCornerStyleCapsule;
  c.buttonSize = UIButtonConfigurationSizeLarge;
  UIButton* b = [UIButton buttonWithConfiguration:c primaryAction:nil];
  [b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
  b.translatesAutoresizingMaskIntoConstraints = NO;
  [b.heightAnchor constraintGreaterThanOrEqualToConstant:50].active = YES;
  return b;
}

- (void)viewDidLoad {
  [super viewDidLoad];
  self.title = T("Crash report", "Crashrapport");
  self.navigationItem.leftBarButtonItem =
      [[[UIBarButtonItem alloc] initWithTitle:T("Not now", "Niet nu")
                                        style:UIBarButtonItemStylePlain
                                       target:self
                                       action:@selector(notNow)] autorelease];

  UILabel* intro = [[[UILabel alloc] init] autorelease];
  intro.text = T("OpenCPN stopped unexpectedly last time. Send a report?",
                    "OpenCPN is de vorige keer onverwacht gestopt. Wil je een rapport sturen?");
  intro.numberOfLines = 0;
  intro.font = [UIFont preferredFontForTextStyle:UIFontTextStyleBody];
  intro.adjustsFontForContentSizeCategory = YES;
  self.intro = intro;

  UITextView* tv = [[[UITextView alloc] init] autorelease];
  tv.editable = NO;
  tv.selectable = YES;
  tv.font = [[UIFontMetrics metricsForTextStyle:UIFontTextStyleFootnote]
      scaledFontForFont:[UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular]];
  tv.adjustsFontForContentSizeCategory = YES;
  tv.textContainerInset = UIEdgeInsetsMake(12, 10, 12, 10);
  tv.layer.cornerRadius = 12;
  tv.layer.masksToBounds = YES;
  self.report = tv;

  self.share = [self buttonWithTitle:T("Share", "Deel")
                              symbol:@"square.and.arrow.up"
                              action:@selector(doShare)];
  self.github = [self buttonWithTitle:T("Open as GitHub issue", "Open als GitHub-issue")
                               symbol:@"arrow.up.right.square"
                               action:@selector(doGithub)];

  UILabel* note = [[[UILabel alloc] init] autorelease];
  note.text = T("GitHub issues are public.", "GitHub-issues zijn openbaar.");
  note.numberOfLines = 0;
  note.textAlignment = NSTextAlignmentCenter;
  note.font = [UIFont preferredFontForTextStyle:UIFontTextStyleFootnote];
  note.adjustsFontForContentSizeCategory = YES;
  self.note = note;

  UIStackView* stack = [[[UIStackView alloc]
      initWithArrangedSubviews:@[ intro, tv, self.share, self.github, note ]] autorelease];
  stack.axis = UILayoutConstraintAxisVertical;
  stack.spacing = 12;
  [stack setCustomSpacing:16 afterView:tv];
  [stack setCustomSpacing:4 afterView:self.github];
  stack.translatesAutoresizingMaskIntoConstraints = NO;
  [self.view addSubview:stack];
  UILayoutGuide* g = self.view.safeAreaLayoutGuide;
  UILayoutGuide* m = self.view.layoutMarginsGuide;
  [NSLayoutConstraint activateConstraints:@[
    [stack.topAnchor constraintEqualToAnchor:g.topAnchor constant:12],
    [stack.bottomAnchor constraintEqualToAnchor:g.bottomAnchor constant:-12],
    [stack.leadingAnchor constraintEqualToAnchor:m.leadingAnchor],
    [stack.trailingAnchor constraintEqualToAnchor:m.trailingAnchor],
  ]];
  [intro setContentCompressionResistancePriority:UILayoutPriorityRequired
                                         forAxis:UILayoutConstraintAxisVertical];
  [self applyLook];
}

// Day: the system's light or dark mode, buttons in the label colour (no blue). Dusk and
// night: dark, all text and buttons in the dimmed red, as the alerts (alert_ios.mm).
- (void)applyLook {
  const int look = ocpnios_UiLook();
  const bool night = look >= kUiDusk;
  UIViewController* host = self.navigationController ?: self;
  host.overrideUserInterfaceStyle = look == kUiLight ? UIUserInterfaceStyleLight : UIUserInterfaceStyleDark;
  UIColor* text = night ? NightRed() : UIColor.labelColor;
  self.view.backgroundColor = night ? UIColor.blackColor : UIColor.systemGroupedBackgroundColor;
  self.intro.textColor = text;
  self.note.textColor = night ? [NightRed() colorWithAlphaComponent:0.85] : UIColor.secondaryLabelColor;
  self.report.textColor = night ? [NightRed() colorWithAlphaComponent:0.85] : UIColor.secondaryLabelColor;
  self.report.backgroundColor =
      night ? [UIColor colorWithWhite:0.08 alpha:1] : UIColor.secondarySystemGroupedBackgroundColor;
  for (UIButton* b in @[ self.share, self.github ]) {
    if (!b.configuration) continue;
    UIButtonConfiguration* c = [[b.configuration copy] autorelease];
    c.baseForegroundColor = text;
    b.configuration = c;
  }
  host.view.tintColor = text;
  // The bar button keeps the label colour on iOS 26 unless it has a tint of its own.
  self.navigationItem.leftBarButtonItem.tintColor = text;
  UINavigationBar* bar = self.navigationController.navigationBar;
  bar.tintColor = text;
  bar.titleTextAttributes = @{NSForegroundColorAttributeName : text};
}

// Dismissed without one of our buttons (another sheet took its place, the system closed
// it): forgotten, so that it can be shown again; the report stays open.
- (void)viewDidDisappear:(BOOL)animated {
  [super viewDidDisappear:animated];
  UINavigationController* nav = self.navigationController;
  if (!nav || nav.isBeingDismissed || nav.presentingViewController == nil) SheetGone(self);
}

- (void)setReportText:(NSString*)text {
  self.report.text = text;
}

- (void)notNow {
  Answered("not now");
  [self.navigationController dismissViewControllerAnimated:YES completion:nil];
}

// Swiped down: the same as Not now.
- (void)presentationControllerDidDismiss:(UIPresentationController*)pc {
  Answered("not now");
}

- (void)doShare {
  UIActivityViewController* avc =
      [[[UIActivityViewController alloc] initWithActivityItems:@[ self.report.text ?: @"" ]
                                         applicationActivities:nil] autorelease];
  UIPopoverPresentationController* pop = avc.popoverPresentationController;
  if (pop) {
    pop.sourceView = self.share;
    pop.sourceRect = self.share.bounds;
  }
  // Dusk and night: the system sheet stays dark; its symbols in the dimmed red.
  if (ocpnios_UiNight()) {
    avc.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    avc.view.tintColor = NightRed();
  }
  UINavigationController* nav = self.navigationController;
  avc.completionWithItemsHandler = ^(UIActivityType, BOOL completed, NSArray*, NSError*) {
    if (!completed) return;  // cancelled: the report stays
    Answered("shared");
    [nav dismissViewControllerAnimated:YES completion:nil];
  };
  [self presentViewController:avc animated:YES completion:nil];
}

- (void)doGithub {
  NSURL* u = [NSURL URLWithString:IssueUrl()];
  if (!u) return;
  Answered("github");
  [[UIApplication sharedApplication] openURL:u options:@{} completionHandler:nil];
  [self.navigationController dismissViewControllerAnimated:YES completion:nil];
}

@end

namespace {

OcpnCrashReportController* g_sheet = nil;  // retained while shown

void ShowSheet();
void Deliver();

void Answered(const char* how) {
  if (!g_pending.valid) return;
  wxLogMessage("ocpnios crash report: %s", how);
  // This run's start, and the time and build of the stop: a MetricKit diagnosis of the
  // same stop that comes later is not offered or sent again (OnMxPayload).
  QByteArray old;
  ReadAll(g_dir + "answered.txt", &old);
  const QStringList lines = QString::fromUtf8(old).split('\n');
  WriteAtomic(g_dir + "answered.txt",
              (g_sessionStart.toString(Qt::ISODate) + '\n' + g_pending.crashTime + '\n' + g_pending.build + '\n' +
               QString::number(g_pending.sig) + '\n' + g_pending.appOffset + '\n' +
               (lines.size() > 5 ? lines.mid(0, 19 * 5).join('\n') + (lines.size() > 19 * 5 ? "\n" : "") : QString()))
                  .toUtf8());
  g_pending = Report();
  [g_sheet autorelease];
  g_sheet = nil;
  if (g_queue.isEmpty()) {
    RemoveFile(g_dir + "pending.json");
    return;
  }
  // The next report, once this sheet has gone.
  g_pending = g_queue.takeFirst();
  SavePending();
  SaveQueue();
  QTimer::singleShot(1500, qApp, [] { Deliver(); });
}

void SheetGone(OcpnCrashReportController* c) {
  if (g_sheet != c) return;
  wxLogMessage("ocpnios crash report: sheet gone without an answer");
  [g_sheet autorelease];
  g_sheet = nil;
}

UIViewController* TopController() {
  UIWindow* best = nil;
  for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    for (UIWindow* w in ((UIWindowScene*)sc).windows) {
      if (!w.rootViewController || w.hidden) continue;
      if (w.isKeyWindow) {
        best = w;
        break;
      }
      if (!best && w.windowLevel == UIWindowLevelNormal) best = w;
    }
    if (best.isKeyWindow) break;
  }
  UIViewController* vc = best.rootViewController;
  while (vc.presentedViewController) vc = vc.presentedViewController;
  return vc;
}

void UpdateSheet() {
  if (g_sheet) [g_sheet setReportText:NS(g_pending.Text())];
}

bool Suppressed() {
  const char* ts = std::getenv("OCPNIOS_TEST_SCREEN");
  return EnvIs("OCPNIOS_NO_CRASHREPORT", "1") || (ts && *ts);
}

void ShowSheet() {
  if (!g_pending.valid || g_sheet || Suppressed()) return;
  // Not while the app is in the background: once it is active again.
  if (QGuiApplication::applicationState() != Qt::ApplicationActive) {
    // Not a single-shot connection: the first change is often to "suspended".
    static QMetaObject::Connection waiting;
    if (waiting) return;
    waiting = QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qApp,
                               [](Qt::ApplicationState st) {
                                 if (st != Qt::ApplicationActive) return;
                                 QObject::disconnect(waiting);
                                 waiting = QMetaObject::Connection();
                                 QTimer::singleShot(500, qApp, [] { ShowSheet(); });
                               });
    return;
  }
  UIViewController* top = TopController();
  if (!top) return;
  // Another sheet coming or going: once it is done.
  if (top.isBeingPresented || top.isBeingDismissed) {
    QTimer::singleShot(1000, qApp, [] { ShowSheet(); });
    return;
  }
  g_sheet = [[OcpnCrashReportController alloc] init];
  UINavigationController* nav = [[[UINavigationController alloc] initWithRootViewController:g_sheet] autorelease];
  const bool pad = UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad;
  nav.modalPresentationStyle = pad ? UIModalPresentationFormSheet : UIModalPresentationPageSheet;
  // A choice with one of the buttons, not by swiping the sheet away.
  nav.modalInPresentation = YES;
  nav.presentationController.delegate = g_sheet;
  [g_sheet loadViewIfNeeded];
  [g_sheet setReportText:NS(g_pending.Text())];
  [g_sheet applyLook];
  wxLogMessage("ocpnios crash report: shown (%s)", g_pending.head.size() > 4
                                                       ? g_pending.head[4].toUtf8().constData()
                                                       : "");
  [top presentViewController:nav animated:YES completion:nil];
}

// ---- automatic reports (OCI-215) ------------------------------------------------------------

NSString* const kAutoKey = @"ocpnios_crash_auto";  // 1 OK, 2 not; absent: not asked yet
enum class Auto { kUnasked, kOn, kOff };

Auto AutoState() {
  switch ([NSUserDefaults.standardUserDefaults integerForKey:kAutoKey]) {
    case 1: return Auto::kOn;
    case 2: return Auto::kOff;
    default: return Auto::kUnasked;
  }
}

bool g_sending = false;
bool g_waited = false;      // MetricKit had its chance in this run
bool g_askedNow = false;    // answered in this run

void Retry() {
  static QTimer* t = nullptr;
  if (!t) {
    t = new QTimer(qApp);
    t->setSingleShot(true);
    QObject::connect(t, &QTimer::timeout, qApp, [] { Deliver(); });
  }
  t->start(10 * 60 * 1000);
}

void SendPending() {
  if (g_sending) return;
  g_sending = true;
  SavePending();  // with its id, so that a second attempt is the same report
  ocpnios_CrashSender()->Send(
      {g_pending.id, g_pending.title, g_pending.build, g_pending.Text()}, [](CrashSendResult r) {
        g_sending = false;
        switch (r) {
          case CrashSendResult::kSent: Answered("sent"); break;
          case CrashSendResult::kNoAccount:
            wxLogMessage("ocpnios crash report: no iCloud account, the sheet instead");
            ShowSheet();
            break;
          default:
            wxLogMessage("ocpnios crash report: %s, kept for later",
                         r == CrashSendResult::kOffline ? "no internet" : "not sent");
            Retry();
        }
      });
}

// The open report: sent, or offered in the sheet. With three or fewer waiting each comes here
// in turn (Answered).
void Deliver() {
  if (!g_pending.valid || Suppressed()) return;
  if (!ocpnios_CrashSender()) return ShowSheet();
  switch (AutoState()) {
    case Auto::kUnasked: return;  // after the question (AskAuto)
    case Auto::kOff:
      // Not right after "Don't Send": at the next start.
      if (!g_askedNow) ShowSheet();
      return;
    case Auto::kOn: break;
  }
  // MetricKit's diagnosis comes just after the start and then goes with the report. Not with
  // more reports waiting: the app may stop again before that.
  if (!g_waited && !g_pending.HasMxCrash() && g_queue.isEmpty()) {
    g_waited = true;
    QTimer::singleShot(5000, qApp, [] { Deliver(); });
    return;
  }
  SendPending();
}

// Nothing else on screen: no sheet, alert, menu or dialog of OpenCPN (the welcome text with
// the licence comes first), and nothing coming or going.
bool ScreenFree() {
  if (QGuiApplication::applicationState() != Qt::ApplicationActive || QApplication::activePopupWidget()) return false;
  const QSize screen = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->size() : QSize();
  for (QWidget* w : QApplication::topLevelWidgets()) {
    if (!w->isVisible()) continue;
    if (w->isModal()) return false;
    // Not a small panel that stays on the chart (an autopilot's): the question would never come.
    if ((w->windowType() == Qt::Dialog || w->windowType() == Qt::Sheet) &&
        4 * w->width() * w->height() > screen.width() * screen.height())
      return false;
  }
  UIViewController* top = TopController();
  return top && !top.presentingViewController && !top.isBeingPresented && !top.isBeingDismissed;
}

void AskAuto() {
  if (!ocpnios_CrashSender() || AutoState() != Auto::kUnasked || Suppressed()) return;
  static int free = 0;
  free = ScreenFree() ? free + 1 : 0;
  if (free < 2) {  // twice in a row: not in the moment between two windows
    QTimer::singleShot(1000, qApp, [] { AskAuto(); });
    return;
  }
  NSString* message = [@[
    T("If OpenCPN stops unexpectedly, the app sends a report to the developer at the next start: what went wrong, the type of device and the last buttons and menus used.",
      "Stopt OpenCPN onverwacht, dan stuurt de app bij de volgende start een rapport naar de ontwikkelaar: wat er misging, het type toestel en de laatste knoppen en menu's."),
    T("Your position, routes and charts are not sent.", "Je positie, routes en kaarten worden niet meegestuurd."),
    T("This helps me a lot and I really appreciate it!", "Je helpt me hier erg mee en ik waardeer het enorm!")
  ] componentsJoinedByString:@"\n\n"];
  UIAlertController* alert =
      [UIAlertController alertControllerWithTitle:T("Send crash reports automatically?",
                                                    "Crashrapporten automatisch sturen?")
                                          message:message
                                   preferredStyle:UIAlertControllerStyleAlert];
  auto answer = [](bool on) {
    [NSUserDefaults.standardUserDefaults setInteger:on ? 1 : 2 forKey:kAutoKey];
    wxLogMessage("ocpnios crash report: automatic %s", on ? "on" : "off");
    g_askedNow = true;
    Deliver();
  };
  [alert addAction:[UIAlertAction actionWithTitle:T("Don't Send", "Niet sturen")
                                            style:UIAlertActionStyleCancel
                                          handler:^(UIAlertAction*) { answer(false); }]];
  UIAlertAction* ok = [UIAlertAction actionWithTitle:@"OK"
                                               style:UIAlertActionStyleDefault
                                             handler:^(UIAlertAction*) { answer(true); }];
  [alert addAction:ok];
  alert.preferredAction = ok;
  ocpnios_StyleAlert(alert);
  wxLogMessage("ocpnios crash report: question shown");
  [TopController() presentViewController:alert animated:YES completion:nil];
}

// A moment after the start, so the chart is on screen and MetricKit had its chance.
void ShowSheetSoon() {
  if (!g_started) return;  // ocpnios_CrashReportStart shows it
  QTimer::singleShot(1500, qApp, [] { Deliver(); });
}

// ---- the actions --------------------------------------------------------------------------

int g_lastToolId = -1;
qint64 g_lastToolMs = 0;

class CrumbEvents : public wxEventFilter {
 public:
  int FilterEvent(wxEvent& e) override {
    const wxEventType t = e.GetEventType();
    if (t == wxEVT_MENU) {
      // The toolbar's own events (wxEVT_TOOL is wxEVT_MENU): logged as "tool:" already.
      if (e.GetId() == g_lastToolId &&
          QDateTime::currentMSecsSinceEpoch() - g_lastToolMs < 3000)
        return Event_Skip;
      // Only items with a fixed text: wx's stock items and OpenCPN's own chart menu
      // (canvas_menu.cpp, ids 1 to 73). Above that the chart menu has items made at run time,
      // which can carry names (routes, targets): those and all others by number.
      const int id = e.GetId();
      QString label;
      if (wxIsStockID(id)) {
        label = QString::fromUtf8(wxGetStockLabel(id, wxSTOCK_NOFLAGS).utf8_str().data());
      } else if (id >= 1 && id <= 73) {
        if (auto* m = dynamic_cast<wxMenu*>(e.GetEventObject()))
          if (wxMenuItem* it = m->FindItem(id))
            label = QString::fromUtf8(it->GetItemLabelText().utf8_str().data());
      }
      AddCrumb("menu: " + (label.isEmpty() ? QString("id %1").arg(id) : Sanitize(label)));
    } else if (t == wxEVT_BUTTON) {
      if (auto* w = dynamic_cast<wxWindow*>(e.GetEventObject())) {
        const QString label = Sanitize(QString::fromUtf8(w->GetLabel().utf8_str().data()));
        if (!label.isEmpty()) AddCrumb("button: " + label);
      }
    }
    return Event_Skip;
  }
};

const char* LookName(int look) {
  switch (look) {
    case kUiDark: return "dark";
    case kUiDusk: return "dusk";
    case kUiNight: return "night";
    default: return "light";
  }
}

class CrumbQt : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* obj, QEvent* ev) override {
    const QEvent::Type t = ev->type();
    if ((t == QEvent::Show || t == QEvent::Hide) && obj->isWidgetType()) {
      auto* w = static_cast<QWidget*>(obj);
      if (!w->isWindow()) return false;
      const Qt::WindowType wt = w->windowType();
      if (wt != Qt::Dialog && wt != Qt::Window && wt != Qt::Sheet) return false;
      const QString title = Sanitize(w->windowTitle());
      if (title.isEmpty()) return false;
      AddCrumb((t == QEvent::Show ? "open: " : "close: ") + title);
    } else if (t == QEvent::DynamicPropertyChange && obj == qApp) {
      auto* pe = static_cast<QDynamicPropertyChangeEvent*>(ev);
      if (pe->propertyName() == "ocpnios_look") {
        static int last = -1;
        const int look = ocpnios_UiLook();
        if (look != last) {
          last = look;
          AddCrumb(QString("look: ") + LookName(look));
          if (g_sheet) [g_sheet applyLook];
        }
      }
    }
    return false;
  }
};

void ObserveApp() {
  NSNotificationCenter* nc = NSNotificationCenter.defaultCenter;
  NSOperationQueue* q = NSOperationQueue.mainQueue;
  [nc addObserverForName:UIApplicationDidBecomeActiveNotification object:nil queue:q
              usingBlock:^(NSNotification*) {
                SetRunning(true);
                AddCrumb("active");
                // Back in the app, perhaps with internet now: a report that waits.
                if (g_started && ocpnios_CrashSender() && AutoState() == Auto::kOn && !g_sheet) ShowSheetSoon();
              }];
  [nc addObserverForName:UIApplicationWillResignActiveNotification object:nil queue:q
              usingBlock:^(NSNotification*) {
                SetRunning(false);
                AddCrumb("inactive");
              }];
  [nc addObserverForName:UIApplicationDidEnterBackgroundNotification object:nil queue:q
              usingBlock:^(NSNotification*) {
                SetRunning(false);
                AddCrumb("background");
              }];
  [nc addObserverForName:UIApplicationWillTerminateNotification object:nil queue:q
              usingBlock:^(NSNotification*) {
                SetRunning(false);
                AddCrumb("quit");
              }];
  [nc addObserverForName:UIApplicationDidReceiveMemoryWarningNotification object:nil queue:q
              usingBlock:^(NSNotification*) { AddCrumb("memory warning"); }];
  [nc addObserverForName:UIContentSizeCategoryDidChangeNotification object:nil queue:q
              usingBlock:^(NSNotification*) {
                NSString* cat = UIApplication.sharedApplication.preferredContentSizeCategory;
                AddCrumb("text size: " + QString::fromNSString(cat).remove("UICTContentSizeCategory"));
              }];
}

// ---- start ----------------------------------------------------------------------------------

void Early() {
  NSArray* dirs = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
  if (!dirs.count) return;
  g_dir = QString::fromNSString(dirs.firstObject) + "/ocpnios-crash/";
  [[NSFileManager defaultManager] createDirectoryAtPath:g_dir.toNSString()
                            withIntermediateDirectories:YES
                                             attributes:nil
                                                  error:nil];
  std::snprintf(g_signalPath, sizeof g_signalPath, "%s", (g_dir + "signal.txt").toUtf8().constData());
  g_sessionStart = QDateTime::currentDateTimeUtc();

  QByteArray data;
  if (ReadAll(g_dir + "crumbs.txt", &data))
    for (const QString& l : QString::fromUtf8(data).split('\n', Qt::SkipEmptyParts)) g_crumbs << l;
  g_prevCrumbs = g_crumbs;

  // A report not answered yet (the app ended while it was open): offered again.
  if (ReadAll(g_dir + "pending.json", &data)) g_pending = Report::From(QJsonDocument::fromJson(data).object());
  // And the reports waiting behind it.
  if (ReadAll(g_dir + "queue.json", &data))
    for (const auto& v : QJsonDocument::fromJson(data).array()) {
      Report q = Report::From(v.toObject());
      if (q.valid) g_queue << q;
    }

  QString cause, when, build, appOffset;
  QStringList sigStack;
  int sig = 0;
  if (ReadAll(g_dir + "signal.txt", &data)) {
    QStringList lines = QString::fromUtf8(data).split('\n', Qt::SkipEmptyParts);
    bool software = false;
    QString image = "opencpn";
    unsigned long long load = 0, size = 0;
    for (const QString& l : lines) {
      if (l.startsWith("signal ")) {
        sig = l.mid(7).toInt();
      } else if (l.startsWith("code ")) {
        software = l.endsWith(" software");
      } else if (l.startsWith("time ")) {
        when = QDateTime::fromSecsSinceEpoch(l.mid(5).toLongLong(), QTimeZone::UTC).toString(Qt::ISODate);
      } else if (l.startsWith("image ")) {
        // "image opencpn load 0x... size 0x... uuid ...": kept for atos -l
        const QStringList w = l.split(' ', Qt::SkipEmptyParts);
        if (w.size() > 1) image = w[1];
        const int li = w.indexOf("load"), si = w.indexOf("size");
        if (li >= 0 && li + 1 < w.size()) load = w[li + 1].toULongLong(nullptr, 16);
        if (si >= 0 && si + 1 < w.size()) size = w[si + 1].toULongLong(nullptr, 16);
        const int bi = w.indexOf("build");
        if (bi >= 0 && bi + 1 < w.size()) build = w[bi + 1];
        sigStack << l.simplified();
      } else if (l.startsWith("frame ")) {
        // A return address in the app: as an offset, the same on every start.
        const unsigned long long a = l.mid(6).toULongLong(nullptr, 16);
        const int i = sigStack.size() - 1;
        if (load && a >= load && a < load + size && appOffset.isEmpty())
          appOffset = QString::number(a - load, 16);
        if (load && a >= load && a < load + size)
          sigStack << QString("%1 %2 + 0x%3 (0x%4)")
                          .arg(i, 2)
                          .arg(image)
                          .arg(QString::number(a - load, 16), QString::number(a, 16));
        else
          sigStack << QString("%1 0x%2").arg(i, 2).arg(QString::number(a, 16));
      }
    }
    cause = QString("%1 (signal %2%3)").arg(SignalName(sig)).arg(sig).arg(software ? ", sent by software" : "");
    QByteArray ex;
    if (ReadAll(g_dir + "exception.txt", &ex)) cause += ", Objective-C " + QString::fromUtf8(ex).trimmed();
    RemoveFile(g_dir + "signal.txt");
  }
  RemoveFile(g_dir + "exception.txt");
  if (cause.isEmpty() && ReadAll(g_dir + "running", &data)) {
    const QStringList l = QString::fromUtf8(data).split('\n');
    const bool sameBuild = !l.isEmpty() && l[0] == Build();
    // A restart of the device ends the app without a signal too: not a crash.
    // kern.boottime can move by a few seconds (clock adjustments): ±60 s is the same boot.
    const bool sameBoot =
        l.size() > 2 && !BootTime().isEmpty() && std::llabs(l[2].toLongLong() - BootTime().toLongLong()) <= 60;
#if TARGET_OS_SIMULATOR
    const bool count = EnvIs("OCPNIOS_CRASHREPORT_UNCLEAN", "1");
#else
    const bool count = true;
#endif
    if (sameBuild && sameBoot && count) {
      build = Info(@"CFBundleVersion");
      cause = "ended in the foreground without a signal (memory, watchdog or hang)";
      if (!g_prevCrumbs.isEmpty()) {
        const QString last = g_prevCrumbs.last();
        when = "after " + last.left(last.indexOf(' '));
      }
    }
  }
  if (!cause.isEmpty()) {
    Report r = NewReport(cause, when, build);
    r.sigStack = sigStack;
    r.sig = sig;
    r.appOffset = appOffset;
    // An older report still open: this one waits behind it.
    if (g_pending.valid) {
      Enqueue(r);
    } else {
      g_pending = r;
      SavePending();
    }
  }
  if (!g_pending.valid && !g_queue.isEmpty()) {
    g_pending = g_queue.takeFirst();
    SavePending();
  }
  SaveQueue();

  SetRunning(true);
  AddCrumb("start " + Build());
  InstallHandlers();
  ObserveApp();
  static OcpnCrashSubscriber* sub = [[OcpnCrashSubscriber alloc] init];
  [[MXMetricManager sharedManager] addSubscriber:sub];
}

}  // namespace

Q_COREAPP_STARTUP_FUNCTION(Early)

void ocpnios_Crumb(const char* utf8) {
  if (!utf8) return;
  if (![NSThread isMainThread]) {  // not meant for other threads; to the main thread then
    Q_ASSERT(!"ocpnios_Crumb off the main thread");
    const QString text = QString::fromUtf8(utf8);
    dispatch_async(dispatch_get_main_queue(), ^{
      AddCrumb(Sanitize(text));
    });
    return;
  }
  AddCrumb(Sanitize(QString::fromUtf8(utf8)));
}

// From options_ios.cpp: the app ends at once (iOS ended it during the ENC prepare), before
// the will-terminate notice reaches this file: a normal end, not an unexpected stop.
// The app ends right after this (_exit): wait for the crumb queue, so "quit" is on disk.
void ocpnios_CrashReportEnding() {
  AddCrumb("quit");
  SetRunning(false);
  dispatch_sync(CrumbQueue(), ^{});
}

// From toolbar_ios.cpp: a tap on a tool, with its label.
void ocpnios_CrumbTool(int id, const char* label) {
  g_lastToolId = id;
  g_lastToolMs = QDateTime::currentMSecsSinceEpoch();
  const QString l = Sanitize(QString::fromUtf8(label ? label : ""));
  AddCrumb("tool: " + (l.isEmpty() ? QString("id %1").arg(id) : l));
}

namespace {
// Own tests only: Documents/ocpnios_test_crash says how to crash (OCPNIOS_TEST_CONFIG=1).
// A fault at another place than "segv": Apple's crash reporter may skip a report with the
// same stack as an earlier one.
__attribute__((noinline)) void TestFaultElsewhere(volatile int* p) { p[4] = 2; }

void TestHook() {
  if (!EnvIs("OCPNIOS_TEST_CONFIG", "1")) return;
  const QString file = HomeDocuments() + "/ocpnios_test_crash";
  RemoveFile(file);
  auto* poll = new QTimer(qApp);
  poll->setInterval(500);
  QObject::connect(poll, &QTimer::timeout, qApp, [file]() {
    QByteArray what;
    if (!ReadAll(file, &what)) return;
    RemoveFile(file);
    what = what.trimmed();
    wxLogMessage("ocpnios crash test: %s", what.constData());
    wxLog::FlushActive();
    if (what == "segv") {
      *reinterpret_cast<volatile int*>(static_cast<uintptr_t>(8)) = 1;
    } else if (what == "segv2") {
      TestFaultElsewhere(nullptr);
    } else if (what == "raise") {
      raise(SIGSEGV);  // sent by software: must end the app, not be returned from
    } else if (what == "kill") {
      kill(getpid(), SIGBUS);
    } else if (what == "abort") {
      std::abort();
    } else if (what == "exception") {
      [NSException raise:NSInternalInconsistencyException format:@"ocpnios crash test"];
    } else if (what == "crumbtest") {
      // One menu choice and one button through wx, as a tap on them sends them.
      // An item with a run-time id (by number), a stock item (wx's label) and a chart
      // menu id (the item's label).
      wxMenu menu;
      wxMenuItem* item = menu.Append(wxID_ANY, "Test menu item");
      menu.Append(wxID_COPY);
      menu.Append(12, "Chart menu test item");
      for (int id : {item->GetId(), int(wxID_COPY), 12}) {
        wxCommandEvent me(wxEVT_MENU, id);
        me.SetEventObject(&menu);
        menu.ProcessEvent(me);
      }
      if (wxWindow* top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr) {
        auto* b = new wxButton(top, wxID_ANY, "Test button");
        b->Hide();
        wxCommandEvent be(wxEVT_BUTTON, b->GetId());
        be.SetEventObject(b);
        b->GetEventHandler()->ProcessEvent(be);
        b->Destroy();
      }
    } else if (what == "share" && g_sheet) {
      [g_sheet doShare];
    } else if (what == "notnow" && g_sheet) {
      [g_sheet notNow];
    } else if (what == "dismiss" && g_sheet) {
      // The sheet closed by someone else, without an answer (another window took over).
      [g_sheet.navigationController.presentingViewController dismissViewControllerAnimated:YES completion:nil];
    } else if (what == "deliver") {
      Deliver();
    } else if (what == "text" && g_pending.valid) {
      WriteAtomic(HomeDocuments() + "/ocpnios_test_report.txt", g_pending.Text().toUtf8());
    } else if (what == "url" && g_pending.valid) {
      WriteAtomic(HomeDocuments() + "/ocpnios_test_issue_url.txt",
                  QString::fromNSString(IssueUrl()).toUtf8());
    } else if (what == "mx" || what == "mxlate") {
      QByteArray json;
      if (!ReadAll(HomeDocuments() + "/ocpnios_test_mx.json", &json)) return;
      NSDictionary* d = [NSJSONSerialization JSONObjectWithData:json.toNSData() options:0 error:nil];
      // mxlate: a period after the stop, as with a delivery right away; only the content fits.
      const QDateTime now = QDateTime::currentDateTimeUtc();
      if ([d isKindOfClass:[NSDictionary class]]) {
        if (what == "mx")
          OnMxPayload(d, now.addDays(-1), now);
        else
          OnMxPayload(d, now.addSecs(7200), now.addSecs(7260));
      }
    }
  });
  poll->start();
}
}  // namespace

void ocpnios_CrashReportStart() {
  if (g_started || g_dir.isEmpty()) return;
  g_started = true;
  qApp->installEventFilter(new CrumbQt(qApp));
  wxEvtHandler::AddFilter(new CrumbEvents);
  if (QScreen* s = QGuiApplication::primaryScreen())
    QObject::connect(s, &QScreen::orientationChanged, qApp, [](Qt::ScreenOrientation o) {
      const bool land = o == Qt::LandscapeOrientation || o == Qt::InvertedLandscapeOrientation;
      AddCrumb(land ? "orientation: landscape" : "orientation: portrait");
    });
  AddCrumb(QString("ready, look ") + LookName(ocpnios_UiLook()));
  TestHook();
  if (g_pending.valid) {
    wxLogMessage("ocpnios crash report: pending");
    ShowSheetSoon();
  }
  QTimer::singleShot(2000, qApp, [] { AskAuto(); });
}

// For Settings > About and Repair (options_ios.cpp).
bool ocpnios_CrashAutoAvailable() { return ocpnios_CrashSender() != nullptr; }

bool ocpnios_CrashAuto() { return AutoState() == Auto::kOn; }

// Off: nothing goes any more, also not the reports that still waited.
void ocpnios_SetCrashAuto(bool on) {
  if (!ocpnios_CrashSender() || on == ocpnios_CrashAuto()) return;
  [NSUserDefaults.standardUserDefaults setInteger:on ? 1 : 2 forKey:kAutoKey];
  wxLogMessage("ocpnios crash report: automatic %s (Settings)", on ? "on" : "off");
  if (on) {
    Deliver();
    return;
  }
  ocpnios_CrashSender()->Cancel();
  g_sending = false;
  while (g_pending.valid) {
    const bool more = !g_queue.isEmpty();
    Answered("dropped");
    if (!more) break;
  }
}
