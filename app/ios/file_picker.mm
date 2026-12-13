// iOS-documentkiezer voor wxFileDialog (wxFD_OPEN).
//
// QIOSFileDialog presenteert zich op de rootViewController. Stond daar al iets op (een
// blad of actieblad), dan verscheen er niets en bleef QFileDialog::exec in zijn eigen lus
// hangen: WeatherRouting > Bestand > Openen liep vast (12 nov 2026). Deze kiezer toont
// zich op de bovenste controller en wacht in de iOS-runloop.
// Aangeroepen vanuit wxFileDialog::ShowModal (wxWidgets-patch, src/qt/filedlg.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstdlib>

#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "color_scheme.h"  // ocpnios_UiNight

#include <wx/intl.h>
#include <wx/log.h>
#include <wx/translation.h>

#include <QDir>
#include <QEventLoop>
#include <QTimer>
#include <QCoreApplication>
#include <functional>
#include <QStandardPaths>
#include <QString>

@interface OcpniosPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property(nonatomic, assign) BOOL done;
@property(nonatomic, strong) NSURL* picked;
@end

@implementation OcpniosPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController*)controller
    didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
  self.picked = urls.firstObject;
  self.done = YES;
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
  self.picked = nil;
  self.done = YES;
}
@end

namespace {
UIViewController* TopController() {
  // Het Qt-hoofdvenster, niet het toetsenbordvenster (UITextEffectsWindow): dat kan key
  // zijn, en een kiezer daarop verscheen niet (12 nov 2026).
  UIWindow* main = nil;
  for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
    if (![sc isKindOfClass:[UIWindowScene class]]) continue;
    for (UIWindow* w in ((UIWindowScene*)sc).windows) {
      if (w.windowLevel != UIWindowLevelNormal || !w.rootViewController) continue;
      if ([NSStringFromClass([w class]) hasPrefix:@"UITextEffects"]) continue;
      if (!main || w.isKeyWindow) main = w;
    }
  }
  UIViewController* vc = main.rootViewController;
  while (vc.presentedViewController && !vc.presentedViewController.isBeingDismissed)
    vc = vc.presentedViewController;
  return vc;
}
}  // namespace

static bool PickImpl(const QString& title, const QString& dir, QString* out, bool folder);
static bool Picked(NSURL* url, const QString& dir, QString* out, bool folder);
static bool PickSound(const QString& dir, QString* out, const QString& current = QString());

// wxQt passes no title to the picker here, so Options marks the next pick as an alarm
// sound when one of its "Select ... sound" buttons is tapped (options_ios.cpp).
static bool s_soundNext = false;
static QString s_soundDir;
static QString s_soundCurrent;
void ocpnios_NextPickIsSound(const QString& soundDir, const QString& current) {
  s_soundNext = true;
  s_soundDir = soundDir;
  s_soundCurrent = current;
}

// A one-shot answer for the next open-file dialog, without the picker: Polar loads its
// last file at start this way (B-34). And the last file the picker gave, for the caller
// to remember.
static QString s_nextPath;
static QString s_lastPicked;
void ocpnios_NextPickIs(const QString& path) { s_nextPath = path; }
QString ocpnios_LastPickedFile() { return s_lastPicked; }
void ocpnios_ClearLastPickedFile() { s_lastPicked.clear(); }

static bool PickOpenFile(const QString& title, const QString& dir, QString* out);

bool ocpnios_pick_open_file(const QString& title, const QString& dir, QString* out) {
  if (!s_nextPath.isEmpty()) {
    *out = s_nextPath;
    s_nextPath.clear();
    return true;
  }
  const bool ok = PickOpenFile(title, dir, out);
  if (ok) s_lastPicked = *out;
  return ok;
}

static bool PickOpenFile(const QString& title, const QString& dir, QString* out) {
  // Alarm sounds (Options > User Interface > Sounds): the built-in sounds as an iOS
  // list with a preview, and Files for an own sound (Xander, 27 Nov 2026).
  const QString soundTitle =
      QString::fromUtf8(wxGetTranslation("Select Sound File").utf8_str().data());
  if (s_soundNext) {
    s_soundNext = false;
    return PickSound(s_soundDir, out, s_soundCurrent);
  }
  if (title == soundTitle || title == "Select Sound File") return PickSound(dir, out);
  return PickImpl(title, dir, out, false);
}

// Map kiezen (wxDirDialog), bijv. Opties › Kaarten › Kaartbestanden › Voeg toe (13 nov 2026).
bool ocpnios_pick_folder(const QString& title, const QString& dir, QString* out) {
  return PickImpl(title, dir, out, true);
}

// The real path of a file or folder, symbolic links resolved: on a device the picker gives
// /private/var/mobile/... where NSHomeDirectory() is /var/mobile/... (/var is a link).
static NSString* RealPath(NSString* p) {
  char buf[PATH_MAX];
  return p.length && realpath(p.fileSystemRepresentation, buf)
             ? [NSString stringWithUTF8String:buf]
             : p;
}

// "dir/name.ext" -> "dir/name (n).ext".
static NSString* NumberedName(NSString* dir, NSString* name, int n) {
  if (n < 2) return [dir stringByAppendingPathComponent:name];
  NSString* ext = name.pathExtension;
  NSString* stem = name.stringByDeletingPathExtension;
  NSString* numbered = [NSString stringWithFormat:@"%@ (%d)", stem, n];
  if (ext.length) numbered = [numbered stringByAppendingPathExtension:ext];
  return [dir stringByAppendingPathComponent:numbered];
}

// A folder outside the app (Files: iCloud Drive, another app, a folder on the Mac) is read
// where it is, but the access the picker gives ends with the app: after a restart the chart
// folders on the Mac (Downloads, Documents/Charts) were unreadable and a rebuild of the
// chart database dropped their charts (6 Dec 2026). So each such folder gets a
// security-scoped bookmark, opened again at the next start (RestoreFolderAccess below).
static NSString* const kFolderBookmarks = @"ocpniosFolderBookmarks";

// A bookmark for the folder: minimal first, else the full one (on the Mac a minimal
// bookmark fails with error 256).
static NSData* FolderBookmark(NSURL* url, NSError** err) {
  NSData* bm = [url bookmarkDataWithOptions:NSURLBookmarkCreationMinimalBookmark
             includingResourceValuesForKeys:nil
                              relativeToURL:nil
                                      error:err];
  if (bm) return bm;
  NSLog(@"ocpnios picker: minimal bookmark for %@: %@ %ld", url.path,
        err && *err ? (*err).domain : @"", err && *err ? (long)(*err).code : 0L);
  if (err) *err = nil;
  return [url bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:err];
}

static void KeepFolderAccess(NSURL* url) {
  NSError* err = nil;
  NSData* bm = FolderBookmark(url, &err);
  if (!bm) {
    wxLogMessage("ocpnios picker: no bookmark for %s: %s %ld %s", [url.path UTF8String],
                 err ? [err.domain UTF8String] : "", err ? (long)err.code : 0L,
                 err ? [err.localizedDescription UTF8String] : "");
    return;
  }
  NSUserDefaults* ud = NSUserDefaults.standardUserDefaults;
  NSMutableDictionary* all = [NSMutableDictionary dictionary];
  NSDictionary* old = [ud dictionaryForKey:kFolderBookmarks];
  if (old) [all addEntriesFromDictionary:old];
  all[RealPath(url.path)] = bm;
  [ud setObject:all forKey:kFolderBookmarks];
  wxLogMessage("ocpnios picker: access to %s kept", [url.path UTF8String]);
}

// At start, before the chart database is read: open the folders picked earlier again. The
// access stays open for the life of the app. A folder that is gone is forgotten.
static void RestoreFolderAccess() {
  NSUserDefaults* ud = NSUserDefaults.standardUserDefaults;
  NSDictionary* all = [ud dictionaryForKey:kFolderBookmarks];
  if (!all.count) return;
  NSMutableDictionary* keep = [NSMutableDictionary dictionary];
  for (NSString* key in all) {
    NSData* bm = all[key];
    if (![bm isKindOfClass:[NSData class]]) continue;
    BOOL stale = NO;
    NSError* err = nil;
    NSURL* url = [NSURL URLByResolvingBookmarkData:bm
                                           options:0
                                     relativeToURL:nil
                               bookmarkDataIsStale:&stale
                                             error:&err];
    if (!url) {
      NSLog(@"ocpnios: folder access %@ lost: %@", key, err.localizedDescription);
      continue;
    }
    const BOOL open = [url startAccessingSecurityScopedResource];
    if (open && stale) {
      NSData* fresh = FolderBookmark(url, nullptr);
      if (fresh) bm = fresh;
    }
    keep[key] = bm;
    NSLog(@"ocpnios: folder access %@: %@", url.path, open ? @"open" : @"not open");
  }
  [ud setObject:keep forKey:kFolderBookmarks];
}
Q_COREAPP_STARTUP_FUNCTION(RestoreFolderAccess)

// A folder removed from My Charts (options_ios.cpp, on Done): its bookmark goes too.
void ocpnios_ForgetFolderAccess(const QString& path) {
  NSUserDefaults* ud = NSUserDefaults.standardUserDefaults;
  NSDictionary* all = [ud dictionaryForKey:kFolderBookmarks];
  NSString* key = RealPath(path.toNSString());
  if (!all[key]) return;
  NSMutableDictionary* keep = [all mutableCopy];
  [keep removeObjectForKey:key];
  [ud setObject:keep forKey:kFolderBookmarks];
  NSLog(@"ocpnios picker: access to %@ forgotten", key);
}

static bool Picked(NSURL* url, const QString& dir, QString* out, bool folder) {
  // Bestand buiten de eigen container (iCloud, andere app): toegang openhouden; de
  // plugin leest het bestand direct na terugkeer.
  const BOOL access = [url startAccessingSecurityScopedResource];
  NSString* path = url.path;
  {
    NSString* h = RealPath(NSHomeDirectory());
    NSString* r = RealPath(path);
    if (folder && access && r.length && ![r hasPrefix:[h stringByAppendingString:@"/"]])
      KeepFolderAccess(url);
  }
  // A file outside the app (iCloud Drive, another app) is copied into the folder the
  // dialog asked for, or Documents. The access to the original ends with the app, and
  // plugins keep the file's folder: GRIB loaded the file once, then wrote its downloads
  // to that folder and found nothing after a restart ("No valid GRIB file", TestFlight
  // build 9). A file in the app's own container (On My iPhone > OpenCPN) is used where it
  // is: compared by real path, as the picker's path and the home folder differ in /private.
  NSString* home = RealPath(NSHomeDirectory());
  NSString* real = RealPath(path);
  if (!folder && real.length && ![real hasPrefix:[home stringByAppendingString:@"/"]]) {
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* destDir = RealPath(dir.toNSString());
    BOOL isDir = NO;
    if (!destDir.length || ![destDir hasPrefix:[home stringByAppendingString:@"/"]] ||
        ![fm fileExistsAtPath:destDir isDirectory:&isDir] || !isDir ||
        ![fm isWritableFileAtPath:destDir])
      destDir = RealPath(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation).toNSString());
    NSString* name = path.lastPathComponent;
    // Nothing in the folder is replaced or removed: a file with the same name and the same
    // contents (an earlier copy) is used as it is; a folder, or a file with other contents,
    // keeps its name and the copy gets a free one, "name (2).ext".
    __block NSString* dest = nil;
    __block BOOL copied = NO;
    __block NSError* copyErr = nil;
    NSError* err = nil;
    NSFileCoordinator* fc = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    [fc coordinateReadingItemAtURL:url
                           options:NSFileCoordinatorReadingWithoutChanges
                             error:&err
                        byAccessor:^(NSURL* readURL) {
                          for (int n = 1; n < 1000 && !dest; n++) {
                            NSString* c = NumberedName(destDir, name, n);
                            BOOL cDir = NO;
                            if (![fm fileExistsAtPath:c isDirectory:&cDir]) {
                              dest = c;
                            } else if (!cDir && [fm contentsEqualAtPath:readURL.path andPath:c]) {
                              dest = c;
                              copied = YES;  // the same file is there already
                            }
                          }
                          if (!dest || copied) return;
                          // Copy under a temporary name first, so a cut-short copy never has
                          // the file's name.
                          NSURL* tmp = [NSURL fileURLWithPath:[destDir stringByAppendingPathComponent:
                                                                   [NSString stringWithFormat:@".ocpnios-%@",
                                                                                              NSUUID.UUID.UUIDString]]];
                          NSError* e = nil;
                          copied = [fm copyItemAtURL:readURL toURL:tmp error:&e] &&
                                   [fm moveItemAtURL:tmp toURL:[NSURL fileURLWithPath:dest] error:&e];
                          if (!copied) {
                            [fm removeItemAtURL:tmp error:nil];
                            copyErr = [e retain];
                          }
                        }];
    [fc release];
    if (copied) {
      if (access) [url stopAccessingSecurityScopedResource];
      path = dest;
    }
    // Not copied: the plugin reads the original, so the access stays open.
    wxLogMessage("ocpnios picker: %s copied to %s: %s %s", [url.path UTF8String],
                 dest ? [dest UTF8String] : "(no free name)", copied ? "yes" : "no",
                 copyErr ? [copyErr.localizedDescription UTF8String]
                         : (err ? [err.localizedDescription UTF8String] : ""));
    [copyErr release];
  }
  *out = QString::fromNSString(path);
  return !out->isEmpty();
}

// A file shared with the app (open_in_ios.cpp): the next file picker gives this path at
// once, without showing the system's picker, so a plugin opens it through its own button.
static QString s_presetPick;
void ocpnios_PresetNextPick(const QString& path) { s_presetPick = path; }

static bool PickImpl(const QString& title, const QString& dir, QString* out, bool folder) {
  if (!s_presetPick.isEmpty() && out && !folder) {
    *out = s_presetPick;
    s_presetPick.clear();
    return true;
  }
  // Own tests only (test_actions_ios.cpp): with a test screen running, a path in
  // OCPNIOS_TEST_PICK is the pick, once, without the system's picker.
  // The path goes through the same handling as a picked file below.
  if (getenv("OCPNIOS_TEST_SCREEN") && getenv("OCPNIOS_TEST_PICK") && out) {
    NSString* p = [NSString stringWithUTF8String:getenv("OCPNIOS_TEST_PICK")];
    unsetenv("OCPNIOS_TEST_PICK");
    if (!p.length) return false;
    return Picked([NSURL fileURLWithPath:p], dir, out, folder);
  }
  UIViewController* top = TopController();
  if (!top || !out) return false;

  UIDocumentPickerViewController* picker =
      [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ folder ? UTTypeFolder : UTTypeItem ]
                                                                  asCopy:NO];
  picker.allowsMultipleSelection = NO;
  // Begin in de map van de dialoog, anders in Documents van de app.
  QString start = dir;
  if (start.isEmpty() || !QDir(start).exists())
    start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  if (!start.isEmpty()) picker.directoryURL = [NSURL fileURLWithPath:start.toNSString()];
  if (!title.isEmpty()) picker.title = title.toNSString();

  OcpniosPickerDelegate* del = [[OcpniosPickerDelegate alloc] init];
  picker.delegate = del;

  // De documentkiezer presenteert zich vertraagd en heeft daarvoor de hoofdwachtrij van
  // iOS nodig (XPC naar de bestandsdienst). In een QEventLoop loopt die niet: de kiezer
  // verscheen nooit, ook de kiezer van Qt zelf niet (12 nov 2026). Daarom wachten in de
  // iOS-runloop; Qt-gebeurtenissen lopen daarin mee.
  // A sheet that is still going away: first let it go, at most 2 s (TopController stops
  // below a sheet that is being dismissed).
  NSDate* settle = [NSDate dateWithTimeIntervalSinceNow:2.0];
  while (top.presentedViewController && [settle timeIntervalSinceNow] > 0) {
    @autoreleasepool {
      CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    }
    top = TopController();
  }
  // Asked for once. The picker is a remote view and comes up late, on the iPad simulator
  // after more than a second; asking again while it was on its way made UIKit drop it
  // (Load in the file menu of Polar on the iPad, 9 Dec 2026). Not up after 10 s: give up
  // instead of waiting forever.
  [top presentViewController:picker animated:YES completion:nil];
  NSDate* giveUp = [NSDate dateWithTimeIntervalSinceNow:10.0];
  while (!del.done) {
    @autoreleasepool {
      CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    }
    if (!picker.presentingViewController && [giveUp timeIntervalSinceNow] < 0) break;
  }

  return del.picked ? Picked(del.picked, dir, out, folder) : false;
}

// ---- alarm sounds ----------------------------------------------------------------

wxString ocpnios_Tr(const char* en, const char* nl);  // ios_tr.cpp

namespace {
// Through the app's own catalogue (ios_tr.cpp), so these texts are translated with
// the rest of the iOS layer.
NSString* T(const char* en, const char* nl) {
  return [NSString stringWithUTF8String:ocpnios_Tr(en, nl).utf8_str().data()];
}
// Short names for OpenCPN's sounds (data/sounds); others by their file name.
NSString* SoundName(NSString* file) {
  NSString* base = file.lastPathComponent.stringByDeletingPathExtension;
  if ([base isEqualToString:@"1bells"]) return T("Ship's bell, one", "Scheepsbel, één slag");
  if ([base isEqualToString:@"2bells"]) return T("Ship's bell, two", "Scheepsbel, twee slagen");
  if ([base isEqualToString:@"beep1"]) return T("Beep", "Pieptoon");
  if ([base isEqualToString:@"beep3"]) return T("Three beeps", "Drie pieptonen");
  if ([base isEqualToString:@"beep_ssl"]) return T("Short beep", "Korte pieptoon");
  if ([base isEqualToString:@"phonering1"]) return T("Phone", "Telefoon");
  return base;
}
}  // namespace

@interface OcpniosSoundList : UITableViewController
@property(nonatomic, retain) NSArray<NSString*>* files;
@property(nonatomic, assign) NSInteger chosen;
@property(nonatomic, assign) NSInteger current;  // the sound set now: a check mark
@property(nonatomic, assign) BOOL done;
@property(nonatomic, assign) BOOL fromFiles;
@property(nonatomic, retain) AVAudioPlayer* player;
@property(nonatomic, copy) void (^onClose)(void);
@end

@implementation OcpniosSoundList
- (void)viewDidLoad {
  [super viewDidLoad];
  self.chosen = -1;
  self.title = T("Sound", "Geluid");
  self.navigationItem.leftBarButtonItem =
      [[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemCancel
                                                     target:self
                                                     action:@selector(cancel)] autorelease];
  UIBarButtonItem* done =
      [[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone
                                                     target:self
                                                     action:@selector(finish)] autorelease];
  done.enabled = NO;
  self.navigationItem.rightBarButtonItem = done;
}
- (void)dealloc {
  [_player stop];
  [_player release];
  [_onClose release];
  [_files release];
  [super dealloc];
}
- (void)cancel {
  self.chosen = -1;
  [self close];
}
// The check mark: the sound tapped last, else the one set now.
- (NSInteger)marked {
  return self.chosen >= 0 ? self.chosen : self.current;
}
- (void)finish { [self close]; }
- (void)close {
  [self.player stop];
  [self dismissViewControllerAnimated:YES
                           completion:^{
                             self.done = YES;
                             if (self.onClose) self.onClose();
                           }];
}
- (NSInteger)numberOfSectionsInTableView:(UITableView*)tv { return 2; }
- (NSInteger)tableView:(UITableView*)tv numberOfRowsInSection:(NSInteger)s {
  return s == 0 ? (NSInteger)self.files.count : 1;
}
- (UITableViewCell*)tableView:(UITableView*)tv cellForRowAtIndexPath:(NSIndexPath*)ip {
  UITableViewCell* c = [tv dequeueReusableCellWithIdentifier:@"s"];
  if (!c)
    c = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault
                                reuseIdentifier:@"s"] autorelease];
  UIListContentConfiguration* cfg = c.defaultContentConfiguration;
  if (ip.section == 0) {
    cfg.text = SoundName(self.files[ip.row]);
    c.accessoryType = ip.row == [self marked] ? UITableViewCellAccessoryCheckmark
                                              : UITableViewCellAccessoryNone;
    cfg.textProperties.color = UIColor.labelColor;
  } else {
    cfg.text = T("Choose from Files", "Kies uit Bestanden");
    cfg.textProperties.color = UIColor.labelColor;  // no blue buttons (Xander, 28 Nov)
    c.accessoryType = UITableViewCellAccessoryNone;
  }
  c.contentConfiguration = cfg;
  return c;
}
- (void)tableView:(UITableView*)tv didSelectRowAtIndexPath:(NSIndexPath*)ip {
  [tv deselectRowAtIndexPath:ip animated:YES];
  if (ip.section == 1) {
    self.fromFiles = YES;
    self.chosen = -1;
    [self close];
    return;
  }
  self.chosen = ip.row;
  self.navigationItem.rightBarButtonItem.enabled = YES;
  [tv reloadData];
  // Preview: play the sound once (also with the ring/silent switch on silent).
  [[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryPlayback error:nil];
  [self.player stop];
  NSURL* url = [NSURL fileURLWithPath:self.files[ip.row]];
  self.player = [[[AVAudioPlayer alloc] initWithContentsOfURL:url error:nil] autorelease];
  [self.player play];
}
@end

static OcpniosSoundList* PresentSoundList(const QString& dir, NSMutableArray<NSString*>* files,
                                          const QString& current) {
  UIViewController* top = TopController();
  if (!top) return nil;
  NSString* d = dir.toNSString();
  for (NSString* f in [[[NSFileManager defaultManager] contentsOfDirectoryAtPath:d error:nil]
           sortedArrayUsingSelector:@selector(compare:)]) {
    NSString* ext = f.pathExtension.lowercaseString;
    if ([ext isEqualToString:@"wav"] || [ext isEqualToString:@"mp3"] ||
        [ext isEqualToString:@"m4a"] || [ext isEqualToString:@"aiff"])
      [files addObject:[d stringByAppendingPathComponent:f]];
  }
  OcpniosSoundList* list =
      [[[OcpniosSoundList alloc] initWithStyle:UITableViewStyleInsetGrouped] autorelease];
  list.files = files;
  [list loadViewIfNeeded];  // viewDidLoad resets the choice
  list.current = -1;
  {
    // The current sound by its file name (a full path, or only "beep1.wav").
    NSString* cur = current.toNSString().lastPathComponent;
    for (NSUInteger i = 0; cur.length && i < files.count; i++)
      if ([files[i].lastPathComponent isEqualToString:cur]) list.current = (NSInteger)i;
  }
  wxLogMessage("ocpnios sound list: current \"%s\", row %d of %d",
               current.toUtf8().constData(), (int)list.current, (int)files.count);
  UINavigationController* nav =
      [[[UINavigationController alloc] initWithRootViewController:list] autorelease];
  nav.modalPresentationStyle = UIModalPresentationFormSheet;
  // Accent as in the rest of the app: dimmed red at dusk and night.
  // Bar buttons in the label colour, not blue (Xander, 28 Nov 2026).
  nav.view.tintColor = UIColor.labelColor;
  if (ocpnios_UiNight()) {
    UIColor* red = [UIColor colorWithRed:0xd0 / 255.0 green:0x60 / 255.0 blue:0x60 / 255.0
                                   alpha:1.0];
    nav.view.tintColor = red;
    [list loadViewIfNeeded];
    list.navigationItem.rightBarButtonItem.tintColor = red;
  }
  [top presentViewController:nav animated:YES completion:nil];
  return list;
}

static bool PickSound(const QString& dir, QString* out, const QString& current) {
  if (!out) return false;
  NSMutableArray<NSString*>* files = [NSMutableArray array];
  OcpniosSoundList* list = PresentSoundList(dir, files, current);
  if (!list) return false;
  // Wait in a Qt event loop, as a modal dialog does: in a bare iOS run loop the list
  // got no touches.
  {
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&loop, list]() {
      if (list.done) loop.quit();
    });
    poll.start(50);
    loop.exec();
  }
  if (list.fromFiles) return PickImpl(QString(), QString(), out, false);
  if (list.chosen < 0 || list.chosen >= (NSInteger)files.count) return false;
  *out = QString::fromNSString(files[list.chosen]);
  return true;
}

// Without waiting (a picker inside another modal window, where a nested event loop
// trips Qt's run-loop assertion): `done` gets the chosen file, or "" when none was
// chosen; "Choose from Files" then opens the document picker the same way.
void ocpnios_ChooseSoundAsync(const QString& dir, std::function<void(const QString&)> done,
                              const QString& current) {
  NSMutableArray<NSString*>* files = [[NSMutableArray array] retain];
  OcpniosSoundList* list = PresentSoundList(dir, files, current);
  if (!list) {
    [files release];
    done(QString());
    return;
  }
  auto* cb = new std::function<void(const QString&)>(std::move(done));
  __block OcpniosSoundList* l = list;
  list.onClose = ^{
    QString path;
    if (l.chosen >= 0 && l.chosen < (NSInteger)files.count)
      path = QString::fromNSString(files[l.chosen]);
    const bool fromFiles = l.fromFiles;
    [files release];
    QTimer::singleShot(0, qApp, [cb, path, fromFiles]() {
      QString p = path;
      if (fromFiles) PickImpl(QString(), QString(), &p, false);
      (*cb)(p);
      delete cb;
    });
  };
}

// The short name of a sound file, as in the sound list (Settings > Alerts and Sounds).
QString ocpnios_SoundDisplayName(const QString& path) {
  return QString::fromNSString(SoundName(path.toNSString()));
}
