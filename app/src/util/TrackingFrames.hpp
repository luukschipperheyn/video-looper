#pragma once

#include <functional>

// Keeps the frame loop running while AppKit tracks a menu or a window resize or move. AppKit then runs its own
// run loop inside glfwPollEvents, so the main loop stops. A timer in that run loop mode runs one frame about
// 60 times a second. It never runs a frame inside another. Create it on the main thread; destroy it before
// anything the frame uses.
class TrackingFrames {
public:
	explicit TrackingFrames(std::function<void()> frame);
	~TrackingFrames();
	TrackingFrames(const TrackingFrames&) = delete;
	TrackingFrames& operator=(const TrackingFrames&) = delete;

private:
	std::function<void()> frame;
	bool inFrame = false;
	void* timer = nullptr; // NSTimer*, retained
};
