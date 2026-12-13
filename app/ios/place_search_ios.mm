// A place by its name (Weather Routing's start and destination, OCI-91): OpenStreetMap's
// Nominatim, the service NavLog uses. Only on a tap on the search line or the keyboard's
// search key, never while typing, and at most one request per second: its usage policy
// (operations.osmfoundation.org/policies/nominatim). Sent: the text typed, the app's
// language and a User-Agent with the app's name and version, nothing about the user.
// The results are © OpenStreetMap contributors; the page says so.
// SPDX-License-Identifier: GPL-2.0-or-later

#import <Foundation/Foundation.h>

#include <cstdlib>
#include <functional>
#include <vector>

#include <QString>

#include "place_search.h"

void ocpnios_SearchPlaces(const QString& text, const QString& lang,
                          std::function<void(bool, std::vector<ocpnios_Place>)> done) {
  static CFAbsoluteTime last = 0;
  // "St. Vincent" finds French hamlets, "Saint Vincent" the island (measured for NavLog).
  QString q = text.trimmed().toLower();
  if (q.startsWith("st. ")) q = "saint " + q.mid(4);
  q.replace(" st. ", " saint ");
  NSString* at = @"https://nominatim.openstreetmap.org/search";
  // Own tests only: an address that does not answer, as without a connection.
  if (getenv("OCPNIOS_TEST_SCREEN") && getenv("OCPNIOS_TEST_PLACES_URL"))
    at = [NSString stringWithUTF8String:getenv("OCPNIOS_TEST_PLACES_URL")];
  NSURLComponents* c = [NSURLComponents componentsWithString:at];
  c.queryItems = @[
    [NSURLQueryItem queryItemWithName:@"q" value:q.toNSString()],
    [NSURLQueryItem queryItemWithName:@"format" value:@"jsonv2"],
    [NSURLQueryItem queryItemWithName:@"limit" value:@"10"],
    [NSURLQueryItem queryItemWithName:@"addressdetails" value:@"0"],
  ];
  NSMutableURLRequest* r = [NSMutableURLRequest requestWithURL:c.URL];
  r.timeoutInterval = 10;
  NSString* v = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
  [r setValue:[NSString stringWithFormat:@"OpenCPN-iOS/%@", v ?: @"0"] forHTTPHeaderField:@"User-Agent"];
  if (!lang.isEmpty()) [r setValue:lang.toNSString() forHTTPHeaderField:@"Accept-Language"];
  const CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
  const double wait = std::max(0.0, last + 1.1 - now);
  last = now + wait;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(wait * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
    [[NSURLSession.sharedSession
        dataTaskWithRequest:r
          completionHandler:^(NSData* data, NSURLResponse* resp, NSError* err) {
            std::vector<ocpnios_Place> out;
            bool ok = !err && [resp isKindOfClass:NSHTTPURLResponse.class] &&
                      ((NSHTTPURLResponse*)resp).statusCode == 200;
            id list = ok && data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
            if (![list isKindOfClass:NSArray.class]) ok = false;
            if (ok)
              for (id o in (NSArray*)list) {
                if (![o isKindOfClass:NSDictionary.class]) continue;
                NSString* name = [o[@"name"] isKindOfClass:NSString.class] ? o[@"name"] : @"";
                NSString* full = [o[@"display_name"] isKindOfClass:NSString.class] ? o[@"display_name"] : @"";
                if (![o[@"lat"] respondsToSelector:@selector(doubleValue)] ||
                    ![o[@"lon"] respondsToSelector:@selector(doubleValue)])
                  continue;
                ocpnios_Place p;
                p.lat = [o[@"lat"] doubleValue];
                p.lon = [o[@"lon"] doubleValue];
                p.detail = QString::fromNSString(full);
                p.name = name.length ? QString::fromNSString(name) : p.detail.section(',', 0, 0);
                // The name is the first part of the full text: not twice.
                if (p.detail.startsWith(p.name + ",")) p.detail = p.detail.mid(p.name.size() + 1).trimmed();
                out.push_back(p);
              }
            dispatch_async(dispatch_get_main_queue(), ^{
              done(ok, out);
            });
          }] resume];
  });
}
