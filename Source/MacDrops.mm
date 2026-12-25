// WebKit takes files that are dropped on a page, but does not tell where they are on the disk, so big sample folders would have to
// be copied. This makes the page let go of them: they go on to the window behind it, which gets their real places.
#import <WebKit/WebKit.h>

static void letGo (NSView* v)
{
    if ([v isKindOfClass: [WKWebView class]]) [v unregisterDraggedTypes];
    for (NSView* s in [v subviews]) letGo (s);
}
void letDropsThrough (void* nsView);
void letDropsThrough (void* nsView) { if (nsView != nullptr) letGo ((__bridge NSView*) nsView); }
