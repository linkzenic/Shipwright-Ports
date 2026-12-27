#pragma once

#import <Foundation/Foundation.h>

namespace AppleUpdate {
static NSString* const Repository = @"linkzenic/Shipwright-Ports";

// Compare the full ports revision, not CFBundleVersion (which can change during signing).
inline NSString* AvailableVersion(NSData* data, NSString* installed, NSString* platform) {
    if (!data.length || data.length > 1024 * 1024) return nil;
    NSDictionary* release = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    if (![release isKindOfClass:NSDictionary.class] || ![@NO isEqual:release[@"draft"]] ||
        ![@NO isEqual:release[@"prerelease"]]) return nil;

    NSString* tag = release[@"tag_name"];
    if (![tag isKindOfClass:NSString.class] || ![tag hasPrefix:@"v"]) return nil;
    NSString* version = [tag substringFromIndex:1];
    NSPredicate* valid = [NSPredicate predicateWithFormat:@"SELF MATCHES %@",
        @"[0-9]{1,8}[.][0-9]{1,8}[.][0-9]{1,8}-ports[.][1-9][0-9]{0,7}"];
    if (![valid evaluateWithObject:installed] || ![valid evaluateWithObject:version] ||
        [version compare:installed options:NSNumericSearch] != NSOrderedDescending) return nil;

    NSArray* assets = release[@"assets"];
    if (![assets isKindOfClass:NSArray.class]) return nil;
    NSString* name = [NSString stringWithFormat:@"Ship-of-Harkinian-%@-%@-unsigned.ipa", version, platform];
    NSString* url = [NSString stringWithFormat:@"https://github.com/%@/releases/download/%@/%@", Repository, tag, name];
    for (NSDictionary* asset in assets) {
        if (![asset isKindOfClass:NSDictionary.class] || ![name isEqual:asset[@"name"]]) continue;
        if ([@"uploaded" isEqual:asset[@"state"]] && [url isEqual:asset[@"browser_download_url"]] &&
            [asset[@"size"] isKindOfClass:NSNumber.class] && [asset[@"size"] longLongValue] > 0) return version;
    }
    return nil;
}
} // namespace AppleUpdate
