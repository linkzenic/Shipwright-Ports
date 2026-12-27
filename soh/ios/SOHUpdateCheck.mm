#import <UIKit/UIKit.h>
#include "SOHUpdateCheck.h"
#include "AppleUpdatePolicy.h"

@interface SOHUpdateBanner : UIView
@end
@implementation SOHUpdateBanner
+ (Class)layerClass { return CAGradientLayer.class; }
@end

namespace {
// Only the main queue touches this state, including late network completions.
bool noticeEnded = false;
bool menuVisible = false;
__weak UIView* activeBanner = nil;

void ShowUpdate(NSString* version) {
    if (noticeEnded) return;
    UIWindow* window = nil;
    for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
        if (scene.activationState != UISceneActivationStateForegroundActive ||
            ![scene isKindOfClass:UIWindowScene.class]) continue;
        for (UIWindow* candidate in ((UIWindowScene*)scene).windows) {
            if (candidate.isKeyWindow) { window = candidate; break; }
        }
        if (window) break;
    }
    if (!window) return;

    // A passive, temporary overlay: no key window change, focus capture, or system notifications.
    UIView* panel = [SOHUpdateBanner new];
    panel.userInteractionEnabled = NO;
    panel.translatesAutoresizingMaskIntoConstraints = NO;
    CAGradientLayer* gradient = (CAGradientLayer*)panel.layer;
    gradient.colors = @[
        (id)[UIColor colorWithRed:.025 green:.075 blue:.23 alpha:.96].CGColor,
        (id)[UIColor colorWithRed:.045 green:.23 blue:.55 alpha:.96].CGColor
    ];
    CGFloat scale = TARGET_OS_TV ? 2.0 : 1.0;
    panel.layer.cornerRadius = 12 * scale;
    panel.layer.borderWidth = scale;
    panel.layer.borderColor = [UIColor colorWithWhite:1 alpha:.8].CGColor;
    panel.layer.cornerCurve = kCACornerCurveContinuous;

    // A quiet status line, not a download action. Let the release wrap on narrow screens.
    UIFont* regular = [UIFont systemFontOfSize:15 * scale weight:UIFontWeightRegular];
    UIFont* bold = [UIFont systemFontOfSize:15 * scale weight:UIFontWeightSemibold];
    UIColor* muted = [UIColor colorWithRed:0.86 green:0.92 blue:1 alpha:1];
    NSMutableAttributedString* message = [[NSMutableAttributedString alloc]
        initWithString:@"Update available\n"
        attributes:@{ NSFontAttributeName: regular, NSForegroundColorAttributeName: muted }];
    [message appendAttributedString:[[NSAttributedString alloc]
        initWithString:[NSString stringWithFormat:@"%@ on GitHub", version]
        attributes:@{ NSFontAttributeName: bold, NSForegroundColorAttributeName:
            UIColor.whiteColor }]];
    UILabel* label = [UILabel new];
    label.translatesAutoresizingMaskIntoConstraints = NO;
    label.numberOfLines = 0;
    label.attributedText = message;
    label.textAlignment = NSTextAlignmentRight;
    [panel addSubview:label];
    [window addSubview:panel];
    activeBanner = panel;
    panel.hidden = menuVisible;
    UILayoutGuide* safe = window.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [panel.topAnchor constraintEqualToAnchor:safe.topAnchor constant:16 * scale],
        [panel.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-20 * scale],
        [panel.widthAnchor constraintLessThanOrEqualToAnchor:safe.widthAnchor multiplier:0.90],
        [label.topAnchor constraintEqualToAnchor:panel.topAnchor constant:10 * scale],
        [label.bottomAnchor constraintEqualToAnchor:panel.bottomAnchor constant:-10 * scale],
        [label.leadingAnchor constraintEqualToAnchor:panel.leadingAnchor constant:16 * scale],
        [label.trailingAnchor constraintEqualToAnchor:panel.trailingAnchor constant:-16 * scale],
    ]];
    panel.alpha = 0;
    [UIView animateWithDuration:0.22 animations:^{ panel.alpha = 1; }];
}
} // namespace

void SOHSetUpdateMenuVisible(bool visible) {
    menuVisible = visible;
    activeBanner.hidden = visible;
}

void SOHEndAppleUpdateNotice() {
    dispatch_async(dispatch_get_main_queue(), ^{
        noticeEnded = true;
        [activeBanner removeFromSuperview];
        activeBanner = nil;
    });
}

void SOHCheckForAppleUpdate() {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSURLSessionConfiguration* config = NSURLSessionConfiguration.ephemeralSessionConfiguration;
        config.timeoutIntervalForRequest = 6;
        config.timeoutIntervalForResource = 12;
        NSURLSession* session = [NSURLSession sessionWithConfiguration:config];
        NSString* endpoint = [NSString stringWithFormat:@"https://api.github.com/repos/%@/releases/latest",
                                                        AppleUpdate::Repository];
        NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:endpoint]];
        [request setValue:@"Shipwright-Ports" forHTTPHeaderField:@"User-Agent"];
        [[session dataTaskWithRequest:request completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
            if (error || ![response isKindOfClass:NSHTTPURLResponse.class] ||
                ((NSHTTPURLResponse*)response).statusCode != 200) return;
            NSString* version = AppleUpdate::AvailableVersion(data, @SOH_PORTS_VERSION, TARGET_OS_TV ? @"tvOS" : @"iOS");
            if (version) dispatch_async(dispatch_get_main_queue(), ^{ ShowUpdate(version); });
        }] resume];
        [session finishTasksAndInvalidate];
    });
}
