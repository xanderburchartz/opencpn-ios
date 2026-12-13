// Files shared with OpenCPN ("Open in" / the share sheet from Files, Mail, AirDrop): the
// URL arrives at Qt's scene delegate. Qt passes it to QDesktopServices, which needs a
// moc-made slot to receive it, and this app is built without moc. So the two methods of
// the scene delegate that carry the URLs are wrapped here: scene:openURLContexts: (the app
// runs) and scene:willConnectToSession:options: (the app is started by the share).
//
// Each file is copied right away, while the access to it is open, into a folder of its own
// in the app's temporary folder; the system's copy in Documents/Inbox (Mail) is removed.
// open_in_ios.cpp takes it from there once the app has started (B-57, 8 Dec 2026).
// SPDX-License-Identifier: GPL-2.0-or-later

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#include <objc/runtime.h>

#include <string>

void ocpnios_OpenInQueued(const std::string& staged);  // open_in_ios.cpp

namespace {

NSString* RealPathOf(NSString* p) {
  char buf[PATH_MAX];
  return p.length && realpath(p.fileSystemRepresentation, buf) ? [NSString stringWithUTF8String:buf] : p;
}

// The system puts a copy of a file shared from Mail in Documents/Inbox. It is ours to remove.
void RemoveFromInbox(NSURL* url) {
  NSString* inbox = RealPathOf([NSHomeDirectory() stringByAppendingPathComponent:@"Documents/Inbox"]);
  NSString* real = RealPathOf(url.path);
  if (!inbox.length || ![real hasPrefix:[inbox stringByAppendingString:@"/"]]) return;
  NSFileManager* fm = NSFileManager.defaultManager;
  [fm removeItemAtPath:real error:nil];
  NSArray* left = [fm contentsOfDirectoryAtPath:inbox error:nil];
  if (left && left.count == 0) [fm removeItemAtPath:inbox error:nil];
}

// At a cold start the same URL comes twice: in the connection options, and Qt's own
// scene:willConnectToSession:options: passes it on to scene:openURLContexts: (seen in the
// simulator, 8 Dec 2026, 7 ms apart). Once is enough; the same file shared again later is not
// the same arrival.
bool SeenJustNow(NSURL* url) {
  static NSMutableDictionary<NSString*, NSDate*>* seen = [[NSMutableDictionary alloc] init];
  NSDate* last = seen[url.absoluteString];
  seen[url.absoluteString] = [NSDate date];
  return last && -last.timeIntervalSinceNow < 2;
}

// The copy runs off the main thread (OCI-69): a large file, or one that iCloud still has to
// download, froze the interface, and at a cold start iOS could end the app for it.
void Fetch(NSURL* url);

void Receive(NSURL* url) {
  if (!url.isFileURL || SeenJustNow(url)) return;
  [url retain];
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    Fetch(url);
    [url release];
  });
}

void Fetch(NSURL* url) {
  const BOOL access = [url startAccessingSecurityScopedResource];
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* dir = [NSTemporaryDirectory()
      stringByAppendingPathComponent:[NSString stringWithFormat:@"ocpnios-open/%@", NSUUID.UUID.UUIDString]];
  [fm createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
  NSString* name = url.lastPathComponent.length ? url.lastPathComponent : @"file";
  NSString* dest = [dir stringByAppendingPathComponent:name];
  __block BOOL copied = NO;
  __block NSError* copyErr = nil;
  NSError* err = nil;
  NSFileCoordinator* fc = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
  [fc coordinateReadingItemAtURL:url
                         options:NSFileCoordinatorReadingWithoutChanges
                           error:&err
                      byAccessor:^(NSURL* readURL) {
                        NSError* e = nil;
                        copied = [fm copyItemAtURL:readURL toURL:[NSURL fileURLWithPath:dest] error:&e];
                        if (!copied) copyErr = [e retain];
                      }];
  [fc release];
  if (access) [url stopAccessingSecurityScopedResource];
  if (copied) RemoveFromInbox(url);  // not copied: the original stays where it is
  NSLog(@"ocpnios open-in: %@ -> %@: %@ %@", url.path, dest, copied ? @"copied" : @"not copied",
        copyErr ? copyErr.localizedDescription : (err ? err.localizedDescription : @""));
  [copyErr release];
  if (!copied) {
    [fm removeItemAtPath:dir error:nil];
    return;
  }
  const std::string staged(dest.fileSystemRepresentation);
  dispatch_async(dispatch_get_main_queue(), ^{ ocpnios_OpenInQueued(staged); });
}

void ReceiveAll(NSSet<UIOpenURLContext*>* contexts) {
  for (UIOpenURLContext* c in contexts) Receive(c.URL);
}

// The other URLs (none expected) go to Qt as before.
NSSet<UIOpenURLContext*>* NotFiles(NSSet<UIOpenURLContext*>* contexts) {
  NSMutableSet* rest = [NSMutableSet set];
  for (UIOpenURLContext* c in contexts)
    if (!c.URL.isFileURL) [rest addObject:c];
  return rest;
}

IMP s_openUrls = nullptr;
IMP s_willConnect = nullptr;

void OpenURLContexts(id self, SEL sel, UIScene* scene, NSSet<UIOpenURLContext*>* contexts) {
  ReceiveAll(contexts);
  NSSet* rest = NotFiles(contexts);
  if (rest.count && s_openUrls)
    ((void (*)(id, SEL, UIScene*, NSSet*))s_openUrls)(self, sel, scene, rest);
}

void WillConnect(id self, SEL sel, UIScene* scene, UISceneSession* session,
                 UISceneConnectionOptions* options) {
  if (s_willConnect)
    ((void (*)(id, SEL, UIScene*, UISceneSession*, UISceneConnectionOptions*))s_willConnect)(
        self, sel, scene, session, options);
  // After Qt has set up its window: the files the app was started with.
  if (options.URLContexts.count) ReceiveAll(options.URLContexts);
}

}  // namespace

// Own tests only (open_in_ios.cpp, OCPNIOS_TEST_OPEN): a path as if it was shared.
void ocpnios_OpenInReceivePath(const char* path) {
  if (path && *path) Receive([NSURL fileURLWithPath:[NSString stringWithUTF8String:path]]);
}

// Qt's scene delegate class is registered when the app loads, so it is there at +load.
@interface OcpniosOpenIn : NSObject
@end
@implementation OcpniosOpenIn
+ (void)load {
  Class cls = NSClassFromString(@"QIOSWindowSceneDelegate");
  if (!cls) {
    NSLog(@"ocpnios open-in: QIOSWindowSceneDelegate not found");
    return;
  }
  SEL open = @selector(scene:openURLContexts:);
  if (Method m = class_getInstanceMethod(cls, open))
    s_openUrls = method_setImplementation(m, (IMP)OpenURLContexts);
  else
    class_addMethod(cls, open, (IMP)OpenURLContexts, "v@:@@");
  SEL connect = @selector(scene:willConnectToSession:options:);
  if (Method m = class_getInstanceMethod(cls, connect))
    s_willConnect = method_setImplementation(m, (IMP)WillConnect);
  else
    class_addMethod(cls, connect, (IMP)WillConnect, "v@:@@@");
}
@end
