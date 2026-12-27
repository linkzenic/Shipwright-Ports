#include "../../soh/ios/AppleUpdatePolicy.h"
#include <cassert>

static NSData* Release(NSString* version, NSString* platform, bool prerelease = false, bool draft = false) {
    NSString* name = [NSString stringWithFormat:@"Ship-of-Harkinian-%@-%@-unsigned.ipa", version, platform];
    NSString* url = [NSString stringWithFormat:@"https://github.com/linkzenic/Shipwright-Ports/releases/download/v%@/%@",
                                               version, name];
    return [NSJSONSerialization dataWithJSONObject:@{
        @"tag_name": [@"v" stringByAppendingString:version], @"draft": @(draft), @"prerelease": @(prerelease),
        @"assets": @[@{@"name": name, @"browser_download_url": url, @"size": @123, @"state": @"uploaded"}]
    } options:0 error:nil];
}

int main(int argc, char** argv) {
    @autoreleasepool {
        using AppleUpdate::AvailableVersion;
        NSData* live = argc == 3 ? [[NSFileHandle fileHandleWithStandardInput] readDataToEndOfFile] : nil;
        for (NSString* platform in @[@"iOS", @"tvOS"]) {
            NSString* current = @"9.3.3-ports.9";
            NSString* newer = @"9.3.3-ports.10";
            NSData* data = Release(newer, platform);
            assert([AvailableVersion(data, current, platform) isEqualToString:newer]);
            assert(!AvailableVersion(data, newer, platform));
            assert(!AvailableVersion(data, current, [platform isEqual:@"iOS"] ? @"tvOS" : @"iOS"));
            assert(!AvailableVersion(data, @"9.3.4-ports.1", platform));
            assert(AvailableVersion(Release(@"9.3.4-ports.1", platform), newer, platform));
            assert(!AvailableVersion(Release(newer, platform, true), current, platform));
            assert(!AvailableVersion(Release(newer, platform, false, true), current, platform));
            assert(!AvailableVersion(Release(@"9.3.4-beta", platform), current, platform));
            assert(!AvailableVersion([@"invalid" dataUsingEncoding:NSUTF8StringEncoding], current, platform));
            if (argc == 3) {
                NSString* old = [NSString stringWithUTF8String:argv[1]];
                NSString* latest = [NSString stringWithUTF8String:argv[2]];
                assert([AvailableVersion(live, old, platform) isEqualToString:latest]);
                assert(!AvailableVersion(live, latest, platform));
            }
        }
    }
}
