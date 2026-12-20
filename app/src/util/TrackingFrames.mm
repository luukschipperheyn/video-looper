#import <Cocoa/Cocoa.h>

#include "util/TrackingFrames.hpp"

#include <utility>

TrackingFrames::TrackingFrames(std::function<void()> frame) : frame(std::move(frame)) {
	// NSEventTrackingRunLoopMode only: in the default mode the main loop runs the frames.
	NSTimer* made = [NSTimer timerWithTimeInterval:1.0 / 60.0
										   repeats:YES
											 block:^(NSTimer*) {
											   if (inFrame) return;
											   inFrame = true;
											   this->frame();
											   inFrame = false;
											 }];
	[[NSRunLoop mainRunLoop] addTimer:made forMode:NSEventTrackingRunLoopMode];
	timer = [made retain];
}

TrackingFrames::~TrackingFrames() {
	NSTimer* made = static_cast<NSTimer*>(timer);
	[made invalidate];
	[made release];
}
