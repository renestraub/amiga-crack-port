/* macOS: the app's own About window, laid out as Apple's apps do (René 2026-12-28): the icon large on the left; on the
 * right the name, the version, the credits (label grey, names beside it), the copyright note; a button "License"
 * bottom right opens the licence in a window of its own. The texts come from Contents/Resources/About.plist
 * (tools/assets/make_mac_credits.py: the credits of the menu's ABOUT page, the note, LICENSE). The standard About
 * panel can't be made wider than 284 pt, hence a window of our own. Compiled with ARC (port/scripts/desktop.sh). */
#import <Cocoa/Cocoa.h>
#include "macos_about.h"

enum { W = 600, H = 356, ICON = 200, X = 272, COL = 90, RIGHT = 300 };

@interface CrackFlippedView : NSView
@end
@implementation CrackFlippedView
- (BOOL)isFlipped { return YES; }   /* y from the top: the layout reads as the mockup */
@end

@interface CrackAbout : NSObject
@end

static NSDictionary *about;         /* About.plist */
static NSString *version_text;      /* "Version 2.0.0-beta.1 (290)" */
static NSWindow *about_win, *license_win;
static CrackAbout *handler;         /* the menu item's target (a menu item holds its target weakly) */

/* a label at x, y (from the top), w wide, wrapped; returns its height */
static CGFloat label(NSView *v, NSString *s, CGFloat size, NSColor *col, CGFloat x, CGFloat y, CGFloat w)
{
    NSTextField *l = [NSTextField wrappingLabelWithString:s ? s : @""];
    NSSize sz;
    l.font = [NSFont systemFontOfSize:size];
    l.textColor = col;
    l.selectable = NO;
    sz = [l.cell cellSizeForBounds:NSMakeRect(0, 0, w, 10000)];
    l.frame = NSMakeRect(x, y, w, sz.height);
    [v addSubview:l];
    return sz.height;
}

static NSWindow *make_window(NSString *title, CGFloat w, CGFloat h, NSWindowStyleMask extra)
{
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | extra
                                                  backing:NSBackingStoreBuffered defer:YES];
    win.title = title;
    win.releasedWhenClosed = NO;    /* kept in a static, shown again */
    [win center];
    return win;
}

@implementation CrackAbout

- (void)showAbout:(id)sender
{
    if (!about_win) {
        NSView *v = [[CrackFlippedView alloc] initWithFrame:NSMakeRect(0, 0, W, H)];
        NSImageView *icon = [NSImageView imageViewWithImage:NSApp.applicationIconImage];
        NSButton *lic = [NSButton buttonWithTitle:@"License" target:self action:@selector(showLicense:)];
        CGFloat y = 124;
        about_win = make_window(@"", W, H, NSWindowStyleMaskFullSizeContentView);
        about_win.titlebarAppearsTransparent = YES;
        about_win.contentView = v;
        icon.imageScaling = NSImageScaleProportionallyUpOrDown;
        icon.frame = NSMakeRect(40, (H - ICON) / 2 - 6, ICON, ICON);
        [v addSubview:icon];
        label(v, @"Crack", 30, NSColor.labelColor, X, 46, RIGHT);
        label(v, version_text, 12, NSColor.labelColor, X, 90, RIGHT);
        for (NSArray *row in about[@"credits"]) {
            label(v, row[0], 12, NSColor.secondaryLabelColor, X, y, COL - 6);
            y += label(v, row[1], 12, NSColor.labelColor, X + COL, y, RIGHT - COL) + 2;
        }
        label(v, about[@"note"], 10, NSColor.labelColor, X, y + 14, RIGHT);
        [lic sizeToFit];
        lic.frame = NSMakeRect(W - lic.frame.size.width - 20, H - lic.frame.size.height - 16, lic.frame.size.width,
                               lic.frame.size.height);
        [v addSubview:lic];
    }
    [about_win makeKeyAndOrderFront:nil];
}

- (void)showLicense:(id)sender
{
    if (!license_win) {
        NSScrollView *sv = [NSTextView scrollableTextView];
        NSTextView *tv = sv.documentView;
        license_win = make_window(@"License", 520, 440, NSWindowStyleMaskResizable);
        tv.editable = NO;
        tv.textContainerInset = NSMakeSize(16, 16);
        tv.font = [NSFont systemFontOfSize:12];
        tv.textColor = NSColor.labelColor;
        tv.string = about[@"license"] ? about[@"license"] : @"";
        license_win.contentView = sv;
    }
    [license_win makeKeyAndOrderFront:nil];
}

@end

void macos_about_install(const char *version)
{
    @autoreleasepool {
        NSString *path = [[NSBundle mainBundle] pathForResource:@"About" ofType:@"plist"];
        NSString *v = [NSString stringWithUTF8String:version], *build;
        NSRange plus = [v rangeOfString:@"+"];
        NSMenu *menu = [NSApp.mainMenu itemAtIndex:0].submenu;
        if (!path || !(about = [NSDictionary dictionaryWithContentsOfFile:path]) || !menu) return;
        if (plus.location != NSNotFound) v = [v substringToIndex:plus.location];   /* build metadata not shown */
        build = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleVersion"];
        version_text = build ? [NSString stringWithFormat:@"Version %@ (%@)", v, build]
                             : [NSString stringWithFormat:@"Version %@", v];
        handler = [CrackAbout new];
        for (NSMenuItem *it in menu.itemArray) {
            if (it.action == @selector(orderFrontStandardAboutPanel:)) {
                it.target = handler;
                it.action = @selector(showAbout:);
            }
        }
    }
}
