#include "mac-window.hpp"
#import <AppKit/AppKit.h>

void coverScreen(WId view)
{
	NSWindow *window = [reinterpret_cast<NSView *>(view) window];
	window.level = NSScreenSaverWindowLevel;
	window.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorStationary |
				    NSWindowCollectionBehaviorFullScreenAuxiliary |
				    NSWindowCollectionBehaviorIgnoresCycle;
	window.hidesOnDeactivate = NO;
	window.hasShadow = NO;
	window.animationBehavior = NSWindowAnimationBehaviorNone;
}
