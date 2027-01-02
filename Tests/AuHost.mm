// A very small DAW for one test: opens the window of the installed AU the way a DAW does and says where it is on the screen, five times a second.
// Like GarageBand it cannot change the size itself: its window only follows the plugin. usage: AuHost state-file in|out
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <Cocoa/Cocoa.h>
#import <CoreAudioKit/CoreAudioKit.h>

static NSWindow* window; static NSView* view; static NSString* state; static NSViewController* vc; static AUAudioUnit* kept;
static void follow()
{
    NSSize s = view.frame.size; if (s.width < 10) return;
    NSRect c = [window contentRectForFrameRect: window.frame];
    if (NSEqualSizes (c.size, s)) return;
    NSRect f = [window frameRectForContentRect: NSMakeRect (c.origin.x, NSMaxY (c) - s.height, s.width, s.height)];
    [window setFrame: f display: YES]; [view setFrameOrigin: NSZeroPoint];
}
static void show (NSView* v)
{
    view = v; if (v == nil) { fprintf (stderr, "no view\n"); exit (3); }
    view.autoresizingMask = NSViewNotSizable;
    NSRect sc = NSScreen.screens[0].frame; NSSize s = v.frame.size; if (s.width < 10) s = NSMakeSize (960, 600);
    window = [[NSWindow alloc] initWithContentRect: NSMakeRect (20, NSMaxY (sc) - 70 - s.height, s.width, s.height) styleMask: NSWindowStyleMaskTitled | NSWindowStyleMaskClosable backing: NSBackingStoreBuffered defer: NO];
    window.contentView.autoresizesSubviews = NO; [window.contentView addSubview: v]; [v setFrameOrigin: NSZeroPoint];
    v.postsFrameChangedNotifications = YES;
    [NSNotificationCenter.defaultCenter addObserverForName: NSViewFrameDidChangeNotification object: v queue: nil usingBlock: ^(NSNotification*) { follow(); }];
    [window makeKeyAndOrderFront: nil]; [NSApp activateIgnoringOtherApps: YES];
    [NSTimer scheduledTimerWithTimeInterval: .2 repeats: YES block: ^(NSTimer*) {
        if (vc != nil && vc.preferredContentSize.width > 10 && ! NSEqualSizes (vc.preferredContentSize, view.frame.size)) [view setFrameSize: vc.preferredContentSize];
        NSRect r = [window convertRectToScreen: [view convertRect: view.bounds toView: nil]];
        [[NSString stringWithFormat: @"{\"x\":%f,\"y\":%f,\"w\":%f,\"h\":%f,\"screen\":[%f,%f]}", r.origin.x, NSMaxY (sc) - NSMaxY (r), r.size.width, r.size.height, sc.size.width, sc.size.height] writeToFile: state atomically: YES encoding: NSUTF8StringEncoding error: nil];
    }];
}
int main (int n, const char** a)
{
    @autoreleasepool
    {
        if (n < 3) return 2;
        state = [[NSString alloc] initWithUTF8String: a[1]]; [NSApplication sharedApplication]; [NSApp setActivationPolicy: NSApplicationActivationPolicyRegular];
        AudioComponentDescription d { 'aumu', 'GbS1', 'Eltk', 0, 0 };
        if (strcmp (a[2], "out") == 0)
            [AUAudioUnit instantiateWithComponentDescription: d options: kAudioComponentInstantiation_LoadOutOfProcess completionHandler: ^(AUAudioUnit* u, NSError* e) {
                if (u == nil) { fprintf (stderr, "no unit: %s\n", e.description.UTF8String); exit (3); }
                kept = u;
                [u requestViewControllerWithCompletionHandler: ^(AUViewControllerBase* c) { dispatch_async (dispatch_get_main_queue(), ^{ vc = c; show (c.view); }); }]; }];
        else
        {
            AudioComponent c = AudioComponentFindNext (nullptr, &d); AudioUnit u = nullptr;
            if (c == nullptr || AudioComponentInstanceNew (c, &u) != noErr || AudioUnitInitialize (u) != noErr) { fprintf (stderr, "the AU does not open\n"); return 3; }
            UInt32 size = 0; Boolean w; if (AudioUnitGetPropertyInfo (u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size, &w) != noErr) { fprintf (stderr, "no window\n"); return 3; }
            auto* info = (AudioUnitCocoaViewInfo*) malloc (size); AudioUnitGetProperty (u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, info, &size);
            NSBundle* b = [NSBundle bundleWithURL: (__bridge NSURL*) info->mCocoaAUViewBundleLocation];
            id<AUCocoaUIBase> f = [[[b classNamed: (__bridge NSString*) info->mCocoaAUViewClass[0]] alloc] init];
            show ([f uiViewForAudioUnit: u withSize: NSMakeSize (400, 300)]);
        }
        [NSApp run];
    }
}
