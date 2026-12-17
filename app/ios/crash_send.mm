// Automatic crash reports: the way out (OCI-215). One small interface, two senders:
//  - CloudKit: the public database of the app's iCloud container, one record per report. The
//    schema lets everyone with iCloud create a report and only our own role read them
//    (app/ios/cloudkit/crash-report.ckdb);
//  - a stand-in for own tests (OCPNIOS_TEST_CONFIG=1 and OCPNIOS_TEST_CRASHSEND=ok, offline,
//    noaccount or error; Documents/ocpnios_test_sendmode changes it while the app runs). It
//    writes Documents/ocpnios_test_sent/<id>.txt and never sends anything.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <CloudKit/CloudKit.h>
#import <Foundation/Foundation.h>

#include <cstdlib>
#include <cstring>
#include <memory>

#include <wx/log.h>

#include "crash_send.h"

#if __has_feature(objc_arc)
#error "crash_send.mm assumes manual reference counting (no ARC)"
#endif

namespace {

using Done = std::function<void(CrashSendResult)>;

class CloudKitSender : public CrashSender {
 public:
  explicit CloudKitSender(NSString* container)
      : m_container([[CKContainer containerWithIdentifier:container] retain]) {}

  void Send(const CrashMessage& m, Done done) override {
    const int run = ++m_run;
    const CrashMessage msg = m;
    [m_container accountStatusWithCompletionHandler:^(CKAccountStatus status, NSError*) {
      dispatch_async(dispatch_get_main_queue(), ^{
        if (run != m_run) return;
        if (status == CKAccountStatusNoAccount || status == CKAccountStatusRestricted)
          done(CrashSendResult::kNoAccount);
        else if (status == CKAccountStatusAvailable)
          Save(run, msg, done);
        else
          done(CrashSendResult::kFailed);
      });
    }];
  }

  void Cancel() override {
    m_run++;
    [m_op cancel];
    [m_op release];
    m_op = nil;
  }

 private:
  void Save(int run, const CrashMessage& m, Done done, int attempt = 1) {
    const CrashMessage msg = m;
    CKRecordID* rid = [[[CKRecordID alloc] initWithRecordName:m.id.toNSString()] autorelease];
    CKRecord* r = [[[CKRecord alloc] initWithRecordType:@"CrashReport" recordID:rid] autorelease];
    r[@"title"] = m.title.toNSString();
    r[@"build"] = m.build.toNSString();
    r[@"text"] = m.text.toNSString();
    CKModifyRecordsOperation* op =
        [[CKModifyRecordsOperation alloc] initWithRecordsToSave:@[ r ] recordIDsToDelete:nil];
    // Never over a record that is there: the report arrived, only its answer did not.
    op.savePolicy = CKRecordSaveIfServerRecordUnchanged;
    op.configuration.timeoutIntervalForRequest = 30;
    op.configuration.timeoutIntervalForResource = 60;
    op.modifyRecordsCompletionBlock = ^(NSArray<CKRecord*>*, NSArray<CKRecordID*>*, NSError* error) {
      NSError* e = error;
      if ([e.domain isEqualToString:CKErrorDomain] && e.code == CKErrorPartialFailure)
        if (NSError* one = e.userInfo[CKPartialErrorsByItemIDKey][rid]) e = one;
      CrashSendResult result = CrashSendResult::kSent;
      bool again = false;
      const NSInteger code = e.code;
      if (e) {
        result = CrashSendResult::kFailed;
        if ([e.domain isEqualToString:CKErrorDomain]) {
          if (code == CKErrorServerRecordChanged) result = CrashSendResult::kSent;
          else if (code == CKErrorZoneBusy && [e.localizedDescription containsString:@"CAS failed"]) {
            // The server's answer to a report that is there already, as the sender may not see
            // it (measured 14 Dec 2026). Also possible when the server is busy: so three times.
            again = attempt < 3;
            result = CrashSendResult::kSent;
          } else if (code == CKErrorNetworkUnavailable || code == CKErrorNetworkFailure)
            result = CrashSendResult::kOffline;
          else if (code == CKErrorNotAuthenticated) result = CrashSendResult::kNoAccount;
        }
      }
      const bool failed = e != nil;
      dispatch_async(dispatch_get_main_queue(), ^{
        if (run != m_run) return;
        if (failed) wxLogMessage("ocpnios crash report: CloudKit error %ld", static_cast<long>(code));
        [m_op release];
        m_op = nil;
        if (!again) {
          done(result);
          return;
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 4 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
          if (run == m_run) Save(run, msg, done, attempt + 1);
        });
      });
    };
    [m_op release];
    m_op = op;
    [m_container.publicCloudDatabase addOperation:op];
  }

  CKContainer* m_container;
  CKModifyRecordsOperation* m_op = nil;
  int m_run = 0;  // main thread only; a change makes the answers under way count for nothing
};

class TestSender : public CrashSender {
 public:
  void Send(const CrashMessage& m, Done done) override {
    const int run = ++m_run;
    const CrashMessage msg = m;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{
      if (run != m_run) return;
      NSString* docs =
          NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
      NSString* mode = [NSString stringWithContentsOfFile:[docs stringByAppendingPathComponent:@"ocpnios_test_sendmode"]
                                                 encoding:NSUTF8StringEncoding
                                                    error:nil];
      if (!mode) mode = [NSString stringWithUTF8String:std::getenv("OCPNIOS_TEST_CRASHSEND")];
      mode = [mode stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
      wxLogMessage("ocpnios crash test: send %s -> %s", msg.id.toUtf8().constData(), mode.UTF8String);
      if ([mode isEqualToString:@"offline"]) return done(CrashSendResult::kOffline);
      if ([mode isEqualToString:@"noaccount"]) return done(CrashSendResult::kNoAccount);
      if (![mode isEqualToString:@"ok"]) return done(CrashSendResult::kFailed);
      NSString* dir = [docs stringByAppendingPathComponent:@"ocpnios_test_sent"];
      [NSFileManager.defaultManager createDirectoryAtPath:dir
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
      NSString* file = [dir stringByAppendingPathComponent:[msg.id.toNSString() stringByAppendingString:@".txt"]];
      // A second copy of a report shows in the test as a file of its own.
      if ([NSFileManager.defaultManager fileExistsAtPath:file]) file = [file stringByAppendingString:@".again"];
      [(msg.title + "\n\n" + msg.text).toNSString() writeToFile:file
                                                     atomically:YES
                                                       encoding:NSUTF8StringEncoding
                                                          error:nil];
      done(CrashSendResult::kSent);
    });
  }
  void Cancel() override { m_run++; }

 private:
  int m_run = 0;
};

}  // namespace

CrashSender* ocpnios_CrashSender() {
  static CrashSender* sender = []() -> CrashSender* {
    const char* config = std::getenv("OCPNIOS_TEST_CONFIG");
    if (config && std::strcmp(config, "1") == 0 && std::getenv("OCPNIOS_TEST_CRASHSEND")) return new TestSender;
    // Without the iCloud right in the signature CloudKit ends the app: only with a container.
    NSString* c = [NSBundle.mainBundle objectForInfoDictionaryKey:@"OCPNiOSCrashContainer"];
    if (![c isKindOfClass:NSString.class] || !c.length) return nullptr;
    return new CloudKitSender(c);
  }();
  return sender;
}
