// Sensoren van het toestel als NMEA 0183 voor OpenCPN's verbindingstype "Ingebouwde GPS".
//
// OpenCPN heeft daarvoor een driver (CommDriverN0183AndroidInt) die op Android via Java
// zinnen krijgt. Op iOS levert dit bestand dezelfde twee functies (androidStartGPS/
// androidStopGPS) en dezelfde events, met:
//   - Core Location: positie, SOG, COG     -> $GPRMC, $GPGGA
//   - kompas (alleen als ingesteld)         -> $HCHDG
//   - barometer (CMAltimeter)               -> $IIXDR,P,<bar>,B,Barometer
// Het kompas meet de stand van het toestel, niet van de boot. Alleen zinvol als het toestel
// vast in de lengterichting zit; daarom standaard uit: de schakelaar "Kompas van dit apparaat" bij
// de verbinding (connections_ios.cpp, OCI-154), bewaard als [Settings] IOSInternalHeading. De
// bovenkant van het scherm is de voorkant, ook liggend. Geeft de boot zelf een koers, dan
// stuurt dit niets: plugins lezen de zinnen zelf en zouden anders twee kompassen zien.
// Op de achtergrond blijft de GPS lopen zolang de verbinding aan staat (UIBackgroundModes
// "location" in Info.plist); iOS toont dan de blauwe locatie-aanduiding.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif
#include <wx/config.h>

#include <QDir>
#include <QFile>

#include <cmath>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "model/comm_bridge.h"
#include "model/comm_drv_n0183_android_int.h"
#include "model/config_vars.h"  // TheBaseConfig
#include "model/own_ship.h"     // gHdt

#import <UIKit/UIKit.h>
#import <CoreLocation/CoreLocation.h>
#import <CoreMotion/CoreMotion.h>
#import <Foundation/Foundation.h>

static wxEvtHandler* s_consumer = nullptr;
static double s_accuracy = -1;  // horizontal accuracy of the last fix, m (B-14)

static bool IsDeviceGps(const std::string& key) {
  return key.find("Internal GPS") != std::string::npos;
}
static void WatchPriorities();

// ---- the compass
// Not in 14.0.1224 (OCI-178, Xander 13 Dec 2026: on his iPhone "het kompas werkt niet goed"):
// no switch, and a setting saved by an earlier build does nothing. true: OCI-154 goes on.
static constexpr bool kCompassInApp = true;
static const char* const kCompassKey = "/Settings/IOSInternalHeading";
// Own tests only (the simulator has no compass): the heading in Documents/ocpnios_test_heading,
// "true,magnetic"; "-" is one iOS does not trust.
bool ocpnios_CompassOn();
static bool TestCompass() {
  static const bool test = getenv("OCPNIOS_TEST_SCREEN") && getenv("OCPNIOS_TEST_COMPASS");
  return test;
}
// The boat has a compass of its own that gives a heading now.
static bool BoatHasHeading() {
  const std::string& src = CommBridge::GetInstance().GetPriorityContainer("heading").active_source;
  return !src.empty() && !IsDeviceGps(src) && !std::isnan(gHdt);
}
// The last heading was this device's and no other follows: gone at once, not after the watchdog.
static void HeadingGone() {
  PriorityContainer& c = CommBridge::GetInstance().GetPriorityContainer("heading");
  if (!IsDeviceGps(c.active_source)) return;
  gHdt = NAN;
  gHdm = NAN;
  c.active_source.clear();
  c.active_identifier.clear();
  c.active_priority = 100;  // any source may be next
  c.recent_active_time = -1;
}

static void SendSentence(const std::string& body) {
  if (!s_consumer) return;
  unsigned char cs = 0;
  for (char c : body) cs ^= (unsigned char)c;
  char tail[8];
  snprintf(tail, sizeof(tail), "*%02X\r\n", cs);
  std::string s = "$" + body + tail;
  auto buf = std::make_shared<std::vector<unsigned char>>(s.begin(), s.end());
  CommDriverN0183AndroidIntEvent ev(wxEVT_COMMDRIVER_N0183_ANDROID_INT, 0);
  ev.SetPayload(buf);
  s_consumer->AddPendingEvent(ev);
}

static std::string LatLon(double deg, bool lat) {
  char hemi = lat ? (deg >= 0 ? 'N' : 'S') : (deg >= 0 ? 'E' : 'W');
  deg = std::fabs(deg);
  int d = (int)deg;
  double m = (deg - d) * 60.0;
  char buf[32];
  if (lat)
    snprintf(buf, sizeof(buf), "%02d%07.4f,%c", d, m, hemi);
  else
    snprintf(buf, sizeof(buf), "%03d%07.4f,%c", d, m, hemi);
  return buf;
}

static void SendFix(CLLocation* loc) {
  if (!loc || loc.horizontalAccuracy < 0) return;
  s_accuracy = loc.horizontalAccuracy;
  time_t t = (time_t)loc.timestamp.timeIntervalSince1970;
  struct tm u;
  gmtime_r(&t, &u);
  double frac = loc.timestamp.timeIntervalSince1970 - (double)t;
  char hms[16], dmy[8];
  snprintf(hms, sizeof(hms), "%02d%02d%05.2f", u.tm_hour, u.tm_min, u.tm_sec + frac);
  snprintf(dmy, sizeof(dmy), "%02d%02d%02d", u.tm_mday, u.tm_mon + 1, u.tm_year % 100);

  std::string pos = LatLon(loc.coordinate.latitude, true) + "," +
                    LatLon(loc.coordinate.longitude, false);
  char sog[16] = "", cog[16] = "";
  if (loc.speed >= 0) snprintf(sog, sizeof(sog), "%.1f", loc.speed * 3600.0 / 1852.0);
  if (loc.course >= 0) snprintf(cog, sizeof(cog), "%.1f", loc.course);

  SendSentence(std::string("GPRMC,") + hms + ",A," + pos + "," + sog + "," + cog + "," +
               dmy + ",,,A");
  // GGA: aantal satellieten geeft iOS niet; HDOP benaderd als nauwkeurigheid/5 m.
  char rest[64];
  snprintf(rest, sizeof(rest), ",1,,%.1f,%.1f,M,,M,,", loc.horizontalAccuracy / 5.0,
           loc.verticalAccuracy >= 0 ? loc.altitude : 0.0);
  SendSentence(std::string("GPGGA,") + hms + "," + pos + rest);
}

// The heading again every second while it does not change (OCI-154). OpenCPN takes a heading
// that has not come for about 10 s as gone, and with speed it turns the ship on with the last
// rate of turn until the next heading comes (MyFrame::OnFrameTenHzTimer); the same heading again
// sets that rate to 0. iOS is asked for every change (kCLHeadingFilterNone); a change of 1 degree
// is sent at once, and the last heading of iOS is sent again when nothing was sent for
// kHeadingQuiet, as long as it is no older than kHeadingRepeatAge and iOS trusts it. Older: iOS
// gives no heading any more, and OpenCPN lets it go after its own 10 s.
// kHeadingQuiet is short because the ship turns on with the rate of the turn until the same
// heading comes again: with the timer of one second it went up to 47 degrees past the end of a
// quarter turn in 2 s (simulator, 15 Dec 2026).
static constexpr double kHeadingRepeatAge = 5.0;  // s
static constexpr double kHeadingQuiet = 0.5;      // s
static constexpr double kHeadingStep = 1.0;       // degrees, a change sent at once
static struct {
  double mag = NAN, tru = -1, acc = -1;
  double at = 0;  // NSDate time of the reading
} s_ios;          // the last heading of iOS
static double s_sentMag = NAN, s_sentAt = 0;  // the last heading sent

static void SendHeading(double magnetic, double trueHeading, double accuracy) {
  if (accuracy < 0 || BoatHasHeading()) return;
  char var[24] = ",";
  if (trueHeading >= 0) {
    const double v = std::remainder(trueHeading - magnetic, 360.0);
    snprintf(var, sizeof(var), "%.1f,%c", std::fabs(v), v < 0 ? 'W' : 'E');
  }
  char b[64];
  snprintf(b, sizeof(b), "HCHDG,%.1f,,,%s", magnetic, var);
  SendSentence(b);
  s_sentMag = magnetic;
  s_sentAt = NSDate.date.timeIntervalSince1970;
}

// A heading of iOS (or of the test file): kept for the repeat, sent when it changed 1 degree.
static void IosHeading(double magnetic, double trueHeading, double accuracy) {
  s_ios.mag = magnetic;
  s_ios.tru = trueHeading;
  s_ios.acc = accuracy;
  s_ios.at = NSDate.date.timeIntervalSince1970;
  if (accuracy >= 0 && !std::isnan(s_sentMag) &&
      std::fabs(std::remainder(magnetic - s_sentMag, 360.0)) < kHeadingStep)
    return;
  SendHeading(magnetic, trueHeading, accuracy);
}

// Called four times a second: the last heading again if none was sent for kHeadingQuiet.
static void RepeatHeading() {
  const double now = NSDate.date.timeIntervalSince1970;
  if (now - s_sentAt < kHeadingQuiet || s_ios.acc < 0 || std::isnan(s_ios.mag)) return;
  if (now - s_ios.at > kHeadingRepeatAge) return;
  SendHeading(s_ios.mag, s_ios.tru, s_ios.acc);
}
static void ForgetHeading() {
  s_ios = {};
  s_sentMag = NAN;
  s_sentAt = 0;
}

@interface OcpnIosGps : NSObject <CLLocationManagerDelegate>
@property(nonatomic, strong) CLLocationManager* manager;
@property(nonatomic, strong) CMAltimeter* altimeter;
@property(nonatomic, strong) CLLocation* last;
@property(nonatomic, strong) NSDate* lastSent;
@property(nonatomic, strong) NSTimer* timer;
@property(nonatomic) BOOL heading;
@property(nonatomic, strong) NSTimer* testTimer;
@property(nonatomic, strong) NSTimer* headingTimer;
@end

@implementation OcpnIosGps
- (void)startHeading {
  if (self.heading && !self.headingTimer) {
    self.headingTimer = [NSTimer timerWithTimeInterval:0.25 repeats:YES block:^(NSTimer* t) {
      RepeatHeading();
    }];
    [NSRunLoop.mainRunLoop addTimer:self.headingTimer forMode:NSRunLoopCommonModes];
  }
  if (!self.heading || ![CLLocationManager headingAvailable]) return;
  self.manager.headingFilter = kCLHeadingFilterNone;  // IosHeading sends a change of 1 degree
  [self followScreen];
  [self.manager startUpdatingHeading];
}
// The top of the screen is ahead, however the device is turned in its mount.
- (void)followScreen {
  UIInterfaceOrientation o = UIInterfaceOrientationPortrait;
  for (UIScene* s in UIApplication.sharedApplication.connectedScenes)
    if ([s isKindOfClass:UIWindowScene.class]) o = ((UIWindowScene*)s).effectiveGeometry.interfaceOrientation;
  // The screen turned right is the device turned left.
  const CLDeviceOrientation d = o == UIInterfaceOrientationLandscapeRight       ? CLDeviceOrientationLandscapeLeft
                                : o == UIInterfaceOrientationLandscapeLeft      ? CLDeviceOrientationLandscapeRight
                                : o == UIInterfaceOrientationPortraitUpsideDown ? CLDeviceOrientationPortraitUpsideDown
                                                                                : CLDeviceOrientationPortrait;
  if (self.manager.headingOrientation == d) return;
  self.manager.headingOrientation = d;
  wxLogMessage("iOS compass: the top of the screen is ahead (orientation %d)", int(d));
}
- (void)startTestCompass {
  if (!self.heading || self.testTimer) return;
  // Own tests: the heading of the test file at this rate, passed on as iOS does. No file: iOS
  // gives no heading.
  const char* hz = getenv("OCPNIOS_TEST_COMPASS_HZ");
  if (TestCompass() && hz && atof(hz) > 0)
    self.testTimer = [NSTimer scheduledTimerWithTimeInterval:1.0 / atof(hz) repeats:YES block:^(NSTimer* t) {
      QFile f(QDir::homePath() + "/Documents/ocpnios_test_heading");
      if (!f.open(QIODevice::ReadOnly)) return;
      const QList<QByteArray> v = f.readAll().trimmed().split(',');
      if (v.size() != 2) return;
      IosHeading(v[1].toDouble(), v[0].toDouble(), v[1] == "-" ? -1 : 5);
    }];
}
- (void)stopTestCompass {
  [self.testTimer invalidate];
  self.testTimer = nil;
}
- (void)useHeading:(BOOL)on {
  self.heading = on;
  on ? [self startTestCompass] : [self stopTestCompass];
  if (on) {
    [self startHeading];
  } else {
    [self.manager stopUpdatingHeading];
    [self.headingTimer invalidate];
    self.headingTimer = nil;
    ForgetHeading();
    HeadingGone();
  }
}

- (void)start {
  self.heading = ocpnios_CompassOn();

  self.manager = [[CLLocationManager alloc] init];
  self.manager.delegate = self;
  self.manager.desiredAccuracy = kCLLocationAccuracyBest;
  self.manager.distanceFilter = kCLDistanceFilterNone;
  self.manager.activityType = CLActivityTypeOtherNavigation;
  self.manager.pausesLocationUpdatesAutomatically = NO;
  [self.manager requestWhenInUseAuthorization];
  // Alleen toegestaan met UIBackgroundModes "location" in Info.plist (app/CMakeLists.txt).
  NSArray* modes = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"UIBackgroundModes"];
  if ([modes containsObject:@"location"]) {
    self.manager.allowsBackgroundLocationUpdates = YES;
    self.manager.showsBackgroundLocationIndicator = YES;
  }
  [self.manager startUpdatingLocation];
  [self startHeading];
  [self startTestCompass];

  if ([CMAltimeter isRelativeAltitudeAvailable]) {
    self.altimeter = [[CMAltimeter alloc] init];
    [self.altimeter startRelativeAltitudeUpdatesToQueue:[NSOperationQueue mainQueue]
                                            withHandler:^(CMAltitudeData* d, NSError* e) {
      if (!d) return;
      double bar = d.pressure.doubleValue / 100.0;  // kPa -> bar
      char b[64];
      snprintf(b, sizeof(b), "IIXDR,P,%.5f,B,Barometer", bar);
      SendSentence(b);
    }];
  }

  // Stilliggend levert iOS soms minder vaak een positie; laatste fix elke seconde
  // herhalen zolang hij jonger is dan 30 s (met zijn eigen tijdstip).
  self.timer = [NSTimer scheduledTimerWithTimeInterval:1.0 repeats:YES block:^(NSTimer* t) {
    if (self.heading) {
      [self followScreen];
      WatchPriorities();  // a compass of the boat goes first
      if (TestCompass() && !getenv("OCPNIOS_TEST_COMPASS_HZ")) {
        QFile f(QDir::homePath() + "/Documents/ocpnios_test_heading");
        if (f.open(QIODevice::ReadOnly)) {
          const QList<QByteArray> v = f.readAll().trimmed().split(',');
          const bool ok = v.size() == 2 && v[1] != "-";
          IosHeading(ok ? v[1].toDouble() : 0, ok ? v[0].toDouble() : -1, ok ? 5 : -1);
        }
      }
    }
    if (TestCompass())
      wxLogMessage("ocpnios test compass: %.1f from '%s'", gHdt,
                   CommBridge::GetInstance().GetPriorityContainer("heading").active_source);
    if (!self.last) return;
    if (self.lastSent && -[self.lastSent timeIntervalSinceNow] < 1.5) return;
    if (-[self.last.timestamp timeIntervalSinceNow] > 30) return;
    SendFix(self.last);
    self.lastSent = [NSDate date];
  }];
  wxLogMessage("iOS interne GPS gestart (kompas %s, barometer %s)", self.heading ? "aan" : "uit",
               self.altimeter ? "aan" : "niet beschikbaar");
}

- (void)stop {
  [self stopTestCompass];
  [self.timer invalidate];
  self.timer = nil;
  [self.manager stopUpdatingLocation];
  [self.manager stopUpdatingHeading];
  self.manager.delegate = nil;
  self.manager = nil;
  [self.headingTimer invalidate];
  self.headingTimer = nil;
  ForgetHeading();
  if (self.heading) HeadingGone();
  [self.altimeter stopRelativeAltitudeUpdates];
  self.altimeter = nil;
}

- (void)locationManager:(CLLocationManager*)m didUpdateLocations:(NSArray<CLLocation*>*)locs {
  CLLocation* loc = locs.lastObject;
  if (!loc) return;
  self.last = loc;
  SendFix(loc);
  self.lastSent = [NSDate date];
}

- (void)locationManager:(CLLocationManager*)m didUpdateHeading:(CLHeading*)h {
  if (self.heading) IosHeading(h.magneticHeading, h.trueHeading, h.headingAccuracy);
}

- (void)locationManager:(CLLocationManager*)m didFailWithError:(NSError*)e {
  wxLogMessage("iOS interne GPS: %s", e.localizedDescription.UTF8String);
}

- (void)locationManagerDidChangeAuthorization:(CLLocationManager*)m {
  wxLogMessage("iOS interne GPS: toestemming %d", (int)m.authorizationStatus);
}
@end

static OcpnIosGps* s_gps = nil;

// The switch at the connection (connections_ios.cpp).
bool ocpnios_CompassAvailable() { return kCompassInApp && ([CLLocationManager headingAvailable] || TestCompass()); }
bool ocpnios_CompassOn() {
  if (!kCompassInApp) return false;
  long h = 0;
  if (wxConfigBase* c = TheBaseConfig()) c->Read(kCompassKey, &h, 0L);
  return h != 0;
}
void ocpnios_SetCompass(bool on) {
  if (wxConfigBase* c = TheBaseConfig()) {
    c->Write(kCompassKey, on ? 1L : 0L);
    c->Flush();
  }
  [s_gps useHeading:on];
  wxLogMessage("iOS compass switched %s", on ? "on" : "off");
}

bool androidStartGPS(wxEvtHandler* consumer) {
  s_consumer = consumer;
  if (!s_gps) s_gps = [[OcpnIosGps alloc] init];
  [s_gps start];
  return true;
}

bool androidStopGPS() {
  [s_gps stop];
  s_gps = nil;
  s_consumer = nullptr;
  s_accuracy = -1;
  return true;
}

// ---------------------------------------------------------------------------
// Default connection: the device GPS without setup (TestFlight feedback build 9:
// "the app does not show up under Privacy > Location Services, so no GPS fix").
// Only when the user has no connection at all, and only once: a connection the user
// deletes stays deleted. A source the user adds later (NMEA, Signal K, N2K gateway)
// goes before the device GPS: OpenCPN gives the first source it saw the highest
// priority, which would be the device GPS. Moved back once per new source, so a
// priority the user sets afterwards stays.
// ---------------------------------------------------------------------------

#include <set>

#include <QTimer>

#include "model/comm_drv_factory.h"
#include "model/conn_params.h"

namespace {

const char* const kDefaultGpsKey = "/Settings/IOSDefaultInternalGPS";

// "a|b|c|" with the device GPS entries moved after the other sources.
std::string DeviceGpsLast(const std::string& map, bool& changed) {
  std::vector<std::string> own, other;
  size_t start = 0;
  while (start < map.size()) {
    size_t bar = map.find('|', start);
    if (bar == std::string::npos) bar = map.size();
    std::string e = map.substr(start, bar - start);
    if (!e.empty()) (IsDeviceGps(e) ? own : other).push_back(e);
    start = bar + 1;
  }
  changed = !own.empty() && !other.empty() && IsDeviceGps(map.substr(0, map.find('|')));
  std::string out;
  for (const auto& e : other) out += e + "|";
  for (const auto& e : own) out += e + "|";
  return out;
}

}  // namespace

static void WatchPriorities() {
  static std::set<std::string> handled;
  auto maps = CommBridge::GetInstance().GetPriorityMaps();
  if (maps.size() < 5) return;
  // A source we have not moved the device GPS behind yet?
  bool fresh = false;
  for (int i : {0, 1, 2, 4}) {  // position, velocity, heading, satellites
    size_t start = 0;
    const std::string& m = maps[i];
    while (start < m.size()) {
      size_t bar = m.find('|', start);
      if (bar == std::string::npos) bar = m.size();
      std::string e = m.substr(start, bar - start);
      if (!e.empty() && !IsDeviceGps(e) && handled.insert(e).second) fresh = true;
      start = bar + 1;
    }
  }
  if (!fresh) return;
  bool any = false;
  for (int i : {0, 1, 2, 4}) {
    bool changed = false;
    std::string m = DeviceGpsLast(maps[i], changed);
    if (changed) maps[i] = m, any = true;
  }
  if (any) {
    wxLogMessage("OCPNIOS device GPS moved after the boat's position source");
    CommBridge::GetInstance().UpdateAndApplyMaps(maps);
  }
}

// The device GPS gives the position now (it is the active position source): the
// horizontal accuracy of its last fix in m, else -1. iOS gives no satellite count, the
// GGA field stays empty and OpenCPN shows 0 satellites (B-14); the status shows this.
double ocpnios_InternalGpsAccuracy() {
  if (!s_consumer || s_accuracy < 0) return -1;
  const std::string& src =
      CommBridge::GetInstance().GetPriorityContainer("position").active_source;
  return IsDeviceGps(src) ? s_accuracy : -1;
}

void ocpnios_ConnectionsChanged();  // connections_ios.cpp

// Called from ocpnios_OnStartupDone (frame_ios.cpp), after OpenCPN started its own
// connections.
void ocpnios_DefaultInternalGps() {
  wxConfigBase* conf = TheBaseConfig();  // opencpn.conf
  bool created = false;
  if (conf) conf->Read(kDefaultGpsKey, &created, false);
  if (!created && TheConnectionParams().empty()) {
    auto* cp = new ConnectionParams();
#ifdef OCPNIOS_OCPN_MASTER  // master renamed the ConnectionParams fields
    cp->type = INTERNAL_GPS;
    cp->serial_port = "Internal GPS";  // as connection_edit.cpp sets it
    cp->data_protocol = PROTO_NMEA0183;
    cp->direction = PortDirection::kInput;
    cp->is_enabled = true;
    cp->is_valid = true;
#else
    cp->Type = INTERNAL_GPS;
    cp->Port = "Internal GPS";  // as connection_edit.cpp sets it
    cp->Protocol = PROTO_NMEA0183;
    cp->IOSelect = DS_TYPE_INPUT;
    cp->bEnabled = true;
    cp->Valid = true;
#endif
    TheConnectionParams().push_back(cp);
    MakeCommDriver(cp);  // asks iOS for location access (internal_gps.mm)
#ifdef OCPNIOS_OCPN_MASTER
    cp->is_setup = true;
#else
    cp->b_IsSetup = true;
#endif
    created = true;
    if (conf) {
      conf->Write(kDefaultGpsKey, true);
      conf->Flush();
    }
    wxLogMessage("OCPNIOS device GPS added as the default connection");
    ocpnios_ConnectionsChanged();  // the Settings list was built before this
  }
  if (!created) return;
  // Only for the connection we created ourselves.
  static QTimer* timer = nullptr;
  if (!timer) {
    timer = new QTimer();
    timer->setInterval(5000);
    QObject::connect(timer, &QTimer::timeout, [] { WatchPriorities(); });
    timer->start();
  }
}
