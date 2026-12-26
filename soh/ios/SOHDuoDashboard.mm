#include "SOHiOSTouchControls.h"
#include "soh/Enhancements/controls/DualScreen.h"
#import <GameController/GameController.h>
#import <UIKit/UIKit.h>
#import <WebKit/WebKit.h>
#include <atomic>
#include <vector>

static std::atomic_bool splitViewport{false};
extern "C" bool SOHDuoUsesSplitViewport() { return splitViewport.load(); }

static CGRect Box(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { return CGRectMake(x, y, w, h); }
static CGRect Panel() { return Box(32, 262 - 256 * 2. / 3, 256, 256 * 2. / 3); }
static CGRect InPanel(CGRect rect) {
    const CGRect p = Panel();
    return Box(p.origin.x + (rect.origin.x - 64) * p.size.width / 192,
               p.origin.y + (rect.origin.y - 80) * p.size.height / 130, rect.size.width * p.size.width / 192,
               rect.size.height * p.size.height / 130);
}
static void Caption(NSString *text, CGRect rect, CGFloat size, BOOL selected) {
    NSMutableParagraphStyle *style = [[NSMutableParagraphStyle alloc] init];
    style.alignment = NSTextAlignmentCenter;
    [text drawInRect:rect
        withAttributes:@{
            NSFontAttributeName : [UIFont fontWithName:@"Georgia-Bold" size:size],
            NSForegroundColorAttributeName : selected ? UIColor.systemYellowColor : UIColor.whiteColor,
            NSParagraphStyleAttributeName : style
        }];
}

@interface SOHDuoDashboard : UIView <WKNavigationDelegate>
- (void)refresh;
@end

@implementation SOHDuoDashboard {
    int32_t state[51];
    int32_t previousState[51];
    BOOL hasPreviousState;
    std::vector<int32_t> frame;
    UIImage *capture;
    NSString *scene;
    WKWebView *guide;
    NSURLSessionDataTask *chapterRequest;
    NSString *guideScrollKey;
    NSArray<UIButton *> *tabs;
    int sequence, session, page, item, target, gear, focusRequest, lastButtons;
    BOOL controller, rotating, surfaceAvailable;
    CGFloat previousX;
    CGRect slots[7], floorButtons[9];
    CGFloat scale, left, top;
}
- (instancetype)init {
    if ((self = [super initWithFrame:CGRectZero])) {
        self.backgroundColor = [UIColor colorWithWhite:.06 alpha:1];
        self.multipleTouchEnabled = NO;
        self.accessibilityIdentifier = @"SOH dashboard";
        NSMutableArray *buttons = [NSMutableArray array];
        for (NSString *title in @[ @"Map", @"Items", @"Equipment", @"Guide" ]) {
            UIButton *button = [UIButton buttonWithType:UIButtonTypeCustom];
            button.accessibilityLabel = title;
            button.tag = buttons.count;
            [button addTarget:self action:@selector(tappedTab:) forControlEvents:UIControlEventTouchUpInside];
            [buttons addObject:button];
            [self addSubview:button];
        }
        tabs = buttons;

        item = -1;
        session = -1;
        focusRequest = -1;
    }
    return self;
}
- (void)tappedTab:(UIButton *)button {
    if (!capture || state[38] || !state[1])
        return;
    controller = NO;
    [self choose:(int)button.tag];
}
- (int)firstPage {
    return 0;
}
- (int)lastPage {
    return state[32] ? 3 : 2;
}
- (void)choose:(int)next {
    page = MAX([self firstPage], MIN([self lastPage], next));
    self.accessibilityValue = @[ @"Map", @"Items", @"Equipment", @"Guide" ][page];
    item = -1;
    target = -1;
    if (guideScrollKey && guide)
        [NSUserDefaults.standardUserDefaults setDouble:guide.scrollView.contentOffset.y forKey:guideScrollKey];
    guideScrollKey = nil;
    [chapterRequest cancel];
    chapterRequest = nil;
    [guide removeFromSuperview];
    guide = nil;
    DualScreen_SetFocus(controller, controller);
    DualScreen_SetPage(page == 3 ? 0 : page);
    if (page == 3)
        [self showGuide];
    [self setNeedsLayout];
    [self setNeedsDisplay];
}
- (void)showGuide {
    WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
    config.defaultWebpagePreferences.allowsContentJavaScript = NO;
    guide = [[WKWebView alloc] initWithFrame:CGRectZero configuration:config];
    guide.navigationDelegate = self;
    guide.allowsBackForwardNavigationGestures = YES;
    [self addSubview:guide];
    NSMutableString *html = [NSMutableString
        stringWithString:
            @"<meta name='viewport' content='width=device-width'><style>body{background:#15191e;color:#f0e8da;"
            @"font:17px/1.45 system-ui;margin:14px}h1,h2{font-family:Georgia;color:#ffe3a0}a{color:#9ad7ff}</style>"];
        NSString *game = @[ @"Ocarina of Time", @"Master Quest" ][state[33]];
        [html appendFormat:@"<h2>%@ walkthrough</h2><ol>", game];
        NSArray *names;
        if (state[33] == 1)
            names = @[
                @"Inside the Deku Tree", @"Dodongo's Cavern", @"Jabu-Jabu's Belly", @"Forest Temple", @"Fire Temple",
                @"Ice Cavern", @"Water Temple", @"Bottom of the Well", @"Shadow Temple", @"Spirit Temple",
                @"Ganon's Castle", @"Gerudo Training Grounds"
            ];
        else
            names = @[
                @"The Beginning", @"Inside the Deku Tree", @"Hyrule Castle", @"Kakariko Village", @"Goron City",
                @"The Lost Woods", @"Dodongo's Cavern", @"Jabu-Jabu's Belly", @"Temple of Time", @"Forest Temple",
                @"Fire Temple", @"Ice Cavern", @"Water Temple", @"Bottom of the Well", @"Shadow Temple",
                @"Gerudo Fortress", @"Spirit Temple", @"Ganon's Castle"
            ];
        for (NSString *name in names) {
                NSString *book = state[33] == 1 ? @"The_Legend_of_Zelda:_Ocarina_of_Time_Master_Quest"
                                                : @"The_Legend_of_Zelda:_Ocarina_of_Time";
                [html appendFormat:@"<li><a href=\"https://strategywiki.org/wiki/%@/%@\">%@</a></li>", book,
                                   [name stringByReplacingOccurrencesOfString:@" " withString:@"_"], name];
        }
        [html appendString:@"</ol>"];
            [html appendString:
                      @"<p><a href='https://www.zeldadungeon.net/ocarina-of-time-walkthrough/'>Zelda Dungeon</a></p>"];
        [guide loadHTMLString:html baseURL:nil];
    [self setNeedsLayout];
}
- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation {
    if (guideScrollKey && webView == guide) {
        CGFloat y = [NSUserDefaults.standardUserDefaults doubleForKey:guideScrollKey];
        [guide.scrollView
            setContentOffset:CGPointMake(0,
                                         MIN(y, MAX(0, guide.scrollView.contentSize.height - guide.bounds.size.height)))
                    animated:NO];
    }
}
- (void)webView:(WKWebView *)webView
    decidePolicyForNavigationAction:(WKNavigationAction *)action
                    decisionHandler:(void (^)(WKNavigationActionPolicy))decision {
    NSURL *url = action.request.URL;
    if (action.navigationType != WKNavigationTypeLinkActivated) {
        decision(WKNavigationActionPolicyAllow);
        return;
    }
    if ([url.host isEqualToString:@"strategywiki.org"] && [url.path hasPrefix:@"/wiki/"]) {
        decision(WKNavigationActionPolicyCancel);
        if (guideScrollKey && guide)
            [NSUserDefaults.standardUserDefaults setDouble:guide.scrollView.contentOffset.y forKey:guideScrollKey];
        NSString *title = [[url.path substringFromIndex:6] stringByReplacingOccurrencesOfString:@"_" withString:@" "];
        guideScrollKey = [@"duo.guide.scroll." stringByAppendingString:title];
        NSURLComponents *api = [NSURLComponents componentsWithString:@"https://strategywiki.org/w/api.php"];
        api.queryItems = @[
            [NSURLQueryItem queryItemWithName:@"action" value:@"parse"],
            [NSURLQueryItem queryItemWithName:@"prop" value:@"text"],
            [NSURLQueryItem queryItemWithName:@"formatversion" value:@"2"],
            [NSURLQueryItem queryItemWithName:@"format" value:@"json"],
            [NSURLQueryItem queryItemWithName:@"redirects" value:@"1"],
            [NSURLQueryItem queryItemWithName:@"page" value:title]
        ];
        [chapterRequest cancel];
        __weak WKWebView *reader = webView;
        NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:api.URL];
        request.timeoutInterval = 10;
        [request setValue:@"Shipwright-Ports/1.0 (iOS walkthrough reader)" forHTTPHeaderField:@"User-Agent"];
        chapterRequest = [NSURLSession.sharedSession
            dataTaskWithRequest:request
              completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
                  if (error.code == NSURLErrorCancelled)
                      return;
                  NSDictionary *result =
                      data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nullptr] : nil;
                  NSString *body = [result isKindOfClass:NSDictionary.class] ? result[@"parse"][@"text"] : nil;
                  if (![body isKindOfClass:NSString.class])
                      body = @"<p>This chapter could not be downloaded. Tap Guide to return to the chapters.</p>";
                  NSString *document =
                      [@"<meta name='viewport' content='width=device-width'><meta http-equiv='Content-Security-Policy' "
                       @"content=\"default-src 'none'; style-src 'unsafe-inline'; img-src https://strategywiki.org "
                       @"https://*.strategywiki.org\"><style>body{background:#15191e;color:#f0e8da;font:17px/1.5 "
                       @"system-ui;margin:14px}a{color:#9ad7ff}img{max-width:100%;height:auto}</"
                       @"style><small>StrategyWiki contributors · <a "
                       @"href='https://creativecommons.org/licenses/by-sa/4.0/'>CC BY-SA 4.0</a></small>"
                          stringByAppendingString:body];
                  dispatch_async(dispatch_get_main_queue(), ^{
                      [reader loadHTMLString:document baseURL:url];
                  });
              }];
        [chapterRequest resume];
    } else if ([url.scheme isEqualToString:@"https"]) {
        decision(WKNavigationActionPolicyCancel);
        [UIApplication.sharedApplication openURL:url options:@{} completionHandler:nil];
    } else {
        decision(url.fragment.length ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
    }
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGRect safe = UIEdgeInsetsInsetRect(self.bounds, self.safeAreaInsets);
    scale = MIN(safe.size.width / 320, safe.size.height / 288);
    left = CGRectGetMidX(safe) - 160 * scale;
    top = CGRectGetMidY(safe) - 144 * scale;
    guide.frame = Box(left, top, 320 * scale, 263 * scale);
    int first = [self firstPage], last = [self lastPage];
    CGFloat width = 304. / (last - first + 1);
    for (UIButton *button in tabs) {
        button.hidden = !capture || state[38] || button.tag < first || button.tag > last;
        button.frame =
            Box(left + (8 + (button.tag - first) * width) * scale, top + 267 * scale, (width - 3) * scale, 19 * scale);
        button.selected = page == button.tag;
    }
}
- (void)refresh {
    UIWindow *window = nil;
    for (UIScene *s in UIApplication.sharedApplication.connectedScenes) {
        if (![s isKindOfClass:UIWindowScene.class] || s.activationState != UISceneActivationStateForegroundActive)
            continue;
        for (UIWindow *w in ((UIWindowScene *)s).windows)
            if (w.isKeyWindow) {
                window = w;
                break;
            }
        if (window)
            break;
    }
    char name[256] = {};
    DualScreen_ReadDashboard(state, nullptr, sequence, name, sizeof(name));
    CGSize size = window.bounds.size;
    UITraitCollection *traits = window.traitCollection;
    BOOL available = window && state[0] && traits.horizontalSizeClass == UIUserInterfaceSizeClassRegular &&
                     traits.verticalSizeClass == UIUserInterfaceSizeClassRegular;
    if (available != surfaceAvailable) {
        surfaceAvailable = available;
        DualScreen_SetSurface(available);
        if (!available) {
            controller = NO;
            [self choose:0];
            sequence = 0;
            capture = nil;
        }
    }
    BOOL active = available && !SOHiOS_MenuIsVisible();
    if (active != splitViewport.exchange(active)) {
        SOHiOS_RefreshOverlay();
        if (!active)
            [self removeFromSuperview];
    }
    if (!active)
        return;
    BOOL needsLayout = NO;
    BOOL needsDisplay = NO;
    if (self.superview != window) {
        [window addSubview:self];
        needsLayout = YES;
        needsDisplay = YES;
    }
    CGRect targetFrame = Box(0, floor(size.height / 2), size.width, ceil(size.height / 2));
    if (!CGRectEqualToRect(self.frame, targetFrame)) {
        self.frame = targetFrame;
        needsLayout = YES;
        needsDisplay = YES;
    }
    if (!hasPreviousState || memcmp(previousState, state, sizeof(state)) != 0) {
        if (!hasPreviousState || previousState[32] != state[32] || previousState[38] != state[38])
            needsLayout = YES;
        memcpy(previousState, state, sizeof(state));
        hasPreviousState = YES;
        needsDisplay = YES;
    }
    if (session != state[37] || page < [self firstPage] || page > [self lastPage]) {
        session = state[37];
        controller = NO;
        [self choose:0];
        needsLayout = YES;
        needsDisplay = YES;
    }
    if (state[6] < 0 || !state[7]) {
        if (sequence != 0 || capture != nil) {
            sequence = 0;
            capture = nil;
            needsLayout = YES;
            needsDisplay = YES;
        }
    }
    if (sequence != state[7] && state[7] > 0 && state[6] >= 0) {
        if (frame.empty())
            frame.resize(1280 * 960);
        BOOL hadCapture = capture != nil;
        DualScreen_ReadDashboard(state, frame.data(), sequence, name, sizeof(name));
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(frame.data(), 1280, 960, 8, 1280 * 4, cs,
                                                 static_cast<CGBitmapInfo>(kCGBitmapByteOrder32Little) |
                                                     static_cast<CGBitmapInfo>(kCGImageAlphaNoneSkipFirst));
        CGImageRef image = CGBitmapContextCreateImage(ctx);
        capture = [UIImage imageWithCGImage:image];
        CGImageRelease(image);
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
        sequence = state[7];
        if (!hadCapture)
            needsLayout = YES;
        needsDisplay = YES;
    }
    NSString *nextScene = [NSString stringWithUTF8String:name];
    if (!scene || ![scene isEqualToString:nextScene]) {
        scene = nextScene;
        needsDisplay = YES;
    }
    [self pollController];
    if (needsLayout)
        [self setNeedsLayout];
    if (needsDisplay && page != 3)
        [self setNeedsDisplay];
}
- (void)crop:(CGRect)src to:(CGRect)dst {
    CGContextRef ctx = UIGraphicsGetCurrentContext();
    CGContextSaveGState(ctx);
    CGContextClipToRect(ctx, dst);
    CGFloat sx = dst.size.width / src.size.width, sy = dst.size.height / src.size.height;
    [capture drawInRect:Box(dst.origin.x - src.origin.x * sx, dst.origin.y - src.origin.y * sy, 320 * sx, 240 * sy)];
    CGContextRestoreGState(ctx);
}
- (void)drawRect:(CGRect)rect {
    CGContextRef ctx = UIGraphicsGetCurrentContext();
    CGContextTranslateCTM(ctx, left, top);
    CGContextScaleCTM(ctx, scale, scale);
    if (!capture || state[38]) {
        if (state[38]) {
            [[UIColor colorWithRed:.34 green:.29 blue:.18 alpha:1] setFill];
            for (NSValue *v in @[
                     [NSValue valueWithCGPoint:CGPointMake(160, 116)], [NSValue valueWithCGPoint:CGPointMake(144, 144)],
                     [NSValue valueWithCGPoint:CGPointMake(176, 144)]
                 ]) {
                CGPoint p = v.CGPointValue;
                CGContextMoveToPoint(ctx, p.x, p.y);
                CGContextAddLineToPoint(ctx, p.x - 16, p.y + 28);
                CGContextAddLineToPoint(ctx, p.x + 16, p.y + 28);
                CGContextClosePath(ctx);
                CGContextFillPath(ctx);
            }
        } else
            [[UIImage imageNamed:@"AppIcon60x60"] drawInRect:Box(115, 99, 90, 90)];
        return;
    }
    CGRect panel = Panel();
    CGFloat hs = state[50] ? 1.5 : .95, y0 = state[50] ? 17 : 0;
    [self crop:Box(0, 16, 150, 62) to:Box(12, 0, 150, 62)];
    CGFloat rx = state[50] ? 218 : 150;
    [self crop:Box(rx, y0, 320 - rx, 78 - y0) to:Box(320 - (320 - rx) * hs, 0, (320 - rx) * hs, (78 - y0) * hs)];
    CGFloat sy = state[19] - 1, sh = state[22] + state[23] + 3 - sy;
    CGFloat mb = 14 + (state[50] == 2 ? 18 : state[30]);
    CGFloat factor = sh > 0 ? MIN(1.8, (panel.origin.y - mb - 4) / sh) : 1;
    CGFloat nativeX = state[18] + state[20] / 2.;
    CGFloat dx = nativeX * (1.5 - factor), dy = (panel.origin.y + mb - sh * factor) / 2;
    if (state[19] >= 120)
        [self crop:Box(0, sy, 63, sh) to:Box(dx, dy, 63 * factor, sh * factor)];
    for (int i = 0; i < 7; i++) {
        int o = 9 + 3 * i;
        CGFloat x = state[o], y = state[o + 1], side = state[o + 2];
        if (i >= 3 && state[19] >= 120)
            slots[i] = Box(dx + x * factor, dy + (y - sy) * factor, side * factor, side * factor);
        else
            slots[i] = Box(320 - (320 - x) * hs, (y - y0) * hs, side * hs, side * hs);
    }
    [self crop:Box(25, 212, 43, 22) to:Box(CGRectGetMaxX(panel) - 34.4, panel.origin.y - 16, 34.4, 17.6)];
    [self crop:Box(64, 80, 192, 130) to:panel];
    if (page == 0) {
        Caption(scene, Box(55, panel.origin.y - 14, 210, 15), 11, NO);
        int count = 1;
        for (int i = 0; i < 8; i++)
            if (state[41 + i])
                ++count;
        CGFloat h = MIN(17., 103. / count), y = 97 + (104 - count * h) / 2;
        for (int i = -1; i < 8; i++) {
            floorButtons[i + 1] = CGRectZero;
            if (count == 1 || (i >= 0 && !state[41 + i]))
                continue;
            CGRect b = InPanel(Box(75, y, 48, h));
            y += h;
            floorButtons[i + 1] = b;
            [UIColor.darkGrayColor setFill];
            UIRectFill(CGRectInset(b, 0, 1));
            int id = i < 0 ? 0 : state[41 + i];
            Caption(i < 0     ? @"Live"
                    : id <= 8 ? [NSString stringWithFormat:@"%dF", 9 - id]
                              : [NSString stringWithFormat:@"B%d", id - 8],
                    b, 9, state[40] == i);
        }
    }
    if (page == 1 && item >= 0) {
        [UIColor.systemYellowColor setStroke];
        UIRectFrame(InPanel(Box(82 + (item % 6) * 26, 97 + (item / 6) * 25, 25, 24)));
        for (int i = 0; i < 7; i++)
            if ((state[4] & (1 << i)) &&
                (target < 0 || target == i))[[UIBezierPath bezierPathWithOvalInRect:slots[i]] stroke]
                ;
    }
    if (page == 2)
        for (int i = 0; i < 12; i++)
            if (((state[35] >> (4 * (i / 3))) & 15) == i % 3 + 1 || (controller && gear == i)) {
                [UIColor.systemYellowColor setStroke];
                UIRectFrame(InPanel(Box(165 + (i % 3) * 25, 98 + (i / 3) * 24, 23, 23)));
            }
    NSArray *titles = @[ @"Map", @"Items", @"Equipment", @"Guide" ];
    CGFloat width = 304. / ([self lastPage] - [self firstPage] + 1);
    for (int i = [self firstPage]; i <= [self lastPage]; i++) {
        CGRect b = Box(8 + (i - [self firstPage]) * width, 267, width - 3, 19);
        [[UIColor colorWithRed:.13 green:.16 blue:.21 alpha:1] setFill];
        [[UIBezierPath bezierPathWithRoundedRect:b cornerRadius:4] fill];
        Caption(titles[i], CGRectOffset(b, 0, 2), 11, page == i);
    }
}
- (CGPoint)point:(UITouch *)touch {
    CGPoint p = [touch locationInView:self];
    return CGPointMake((p.x - left) / scale, (p.y - top) / scale);
}
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    CGPoint p = [self point:touches.anyObject];
    previousX = p.x;
    rotating = page == 2 && state[1] && CGRectContainsPoint(InPanel(Box(64, 80, 96, 130)), p);
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    CGPoint p = [self point:touches.anyObject];
    if (rotating)
        DualScreen_SetRotate((int)lround((p.x - previousX) * 420));
    previousX = p.x;
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    CGPoint p = [self point:touches.anyObject];
    if (rotating) {
        rotating = NO;
        return;
    }
    if (!capture || state[38])
        return;
    if (p.y >= 267 && p.y <= 286 && p.x >= 8 && p.x < 312) {
        controller = NO;
        [self choose:[self firstPage] + (int)((p.x - 8) * ([self lastPage] - [self firstPage] + 1) / 304)];
        return;
    }
    if (!state[1])
        return;
    if (page == 0)
        for (int i = 0; i < 9; i++)
            if (CGRectContainsPoint(floorButtons[i], p))
                DualScreen_SetFloor(i - 1);
    if (page == 2)
        for (int i = 0; i < 12; i++)
            if (CGRectContainsPoint(InPanel(Box(164 + i % 3 * 25, 98 + i / 3 * 24, 25, 24)), p))
                DualScreen_SetGear(i, state[6]);
    if (page != 1)
        return;
    if (item >= 0)
        for (int i = 0; i < 7; i++)
            if ((state[4] & (1 << i)) && CGRectContainsPoint(CGRectInset(slots[i], -2, -2), p)) {
                DualScreen_SetAssign(item, i + 1, state[6]);
                item = -1;
                [self setNeedsDisplay];
                return;
            }
    for (int i = 0; i < 24; i++)
        if ((state[3] & (1 << i)) && CGRectContainsPoint(InPanel(Box(82 + i % 6 * 26, 97 + i / 6 * 25, 26, 25)), p)) {
            item = i;
            DualScreen_SetFocus(true, false);
            [self setNeedsDisplay];
            return;
        }
}
- (void)pollController {
    GCExtendedGamepad *g = GCController.current.extendedGamepad;
    int buttons = (g.dpad.left.pressed ? 1 : 0) | (g.dpad.right.pressed ? 2 : 0) | (g.dpad.up.pressed ? 4 : 0) |
                  (g.dpad.down.pressed ? 8 : 0) | (g.buttonA.pressed ? 16 : 0) | (g.buttonB.pressed ? 32 : 0) |
                  (g.leftShoulder.pressed ? 64 : 0) | (g.rightShoulder.pressed ? 128 : 0) |
                  (g.leftThumbstickButton.pressed ? 256 : 0);
    int edges = buttons & ~lastButtons;
    lastButtons = buttons;
    BOOL requested = focusRequest >= 0 && state[8] != focusRequest;
    focusRequest = state[8];
    if ((requested || ((edges & 256) && (state[0] & 2))) && state[1]) {
        controller = !controller;
        DualScreen_SetFocus(controller, controller);
        if (controller && page == 1)
            item = 0;
        [self setNeedsDisplay];
        return;
    }
    if (!controller)
        return;
    if (!state[1] || edges & 32) {
        controller = NO;
        item = target = -1;
        DualScreen_SetFocus(false, false);
        [self setNeedsDisplay];
        return;
    }
    if (edges & 192) {
        [self choose:page + ((edges & 128) ? 1 : -1)];
        return;
    }
    int horizontal = (edges & 2 ? 1 : 0) - (edges & 1 ? 1 : 0), vertical = (edges & 8 ? 1 : 0) - (edges & 4 ? 1 : 0);
    if (page == 1 && target >= 0) {
        if (horizontal || vertical) {
            for (int i = 0; i < 7; i++) {
                target = (target + 7 + (horizontal ? horizontal : vertical)) % 7;
                if (state[4] & (1 << target))
                    break;
            }
            [self setNeedsDisplay];
        }
        if (edges & 16) {
            DualScreen_SetAssign(item, target + 1, state[6]);
            target = -1;
            [self setNeedsDisplay];
        }
    } else if (page == 1) {
        int nextItem = MAX(0, MIN(23, MAX(item, 0) + horizontal + 6 * vertical));
        if (nextItem != item) {
            item = nextItem;
            [self setNeedsDisplay];
        }
        if ((edges & 16) && (state[3] & (1 << item)))
            for (int i = 0; i < 7; i++)
                if (state[4] & (1 << i)) {
                    target = i;
                    [self setNeedsDisplay];
                    break;
                }
    } else if (page == 2) {
        int nextGear = MAX(0, MIN(11, gear + horizontal + 3 * vertical));
        if (nextGear != gear) {
            gear = nextGear;
            [self setNeedsDisplay];
        }
        if (edges & 16)
            DualScreen_SetGear(gear, state[6]);
    } else if (page == 0 && vertical) {
        for (int i = state[40] + vertical; i >= -1 && i < 8; i += vertical)
            if (i == -1 || state[41 + i]) {
                DualScreen_SetFloor(i);
                break;
            }
    } else if (page == 3 && vertical) {
        UIScrollView *scroll = guide.scrollView;
        [scroll setContentOffset:CGPointMake(0, MAX(0, MIN(scroll.contentSize.height - scroll.bounds.size.height,
                                                           scroll.contentOffset.y + vertical * 120)))
                        animated:YES];
    }
}
@end

extern "C" void SOHDuoStartDashboard() {
    dispatch_async(dispatch_get_main_queue(), ^{
        static SOHDuoDashboard *dashboard;
        if (dashboard)
            return;
        dashboard = [[SOHDuoDashboard alloc] init];
        CADisplayLink *link = [CADisplayLink displayLinkWithTarget:dashboard selector:@selector(refresh)];
        link.preferredFramesPerSecond = 30;
        [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    });
}
