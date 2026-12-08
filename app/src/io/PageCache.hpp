#pragma once

#include "io/SourceLoad.hpp"
#include "io/VideoSource.hpp"

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Opens the Videos on one Web interface page ahead of a tap, and stops them off the render thread.
// setPage, take, and retire run on the main thread. The worker owns a source until take moves it out.
class PageCache {
public:
	// makeDecoder makes a closed decoder; it is called on the worker.
	explicit PageCache(std::function<std::unique_ptr<VideoDecoder>()> makeDecoder);
	~PageCache();
	PageCache(const PageCache&) = delete;
	PageCache& operator=(const PageCache&) = delete;

	// videos are in tap order. Each Video is opened at its own loop range. Passing the same page again does
	// nothing. An empty list drops what is open.
	void setPage(std::vector<PageVideo> videos);
	// Moves a ready Video and its first frame out. Null when that Video is not open yet, or it was opened
	// at a different loop range.
	std::unique_ptr<VideoDecoder> take(const std::string& path, float loopStart, float loopLength,
	                                   std::vector<unsigned char>& frame, int& w, int& h);
	// Stops src on the worker.
	void retire(std::unique_ptr<VideoDecoder> src);
	void shutdown();

private:
	struct Slot {
		PageVideo video;
		std::unique_ptr<VideoDecoder> source;
		std::vector<unsigned char> frame;
		int w = 0;
		int h = 0;
		bool ready = false;
		bool failed = false;
	};

	void run();
	bool missing() const;
	PageVideo nextMissing() const;

	std::function<std::unique_ptr<VideoDecoder>()> makeDecoder;
	std::mutex mu;
	std::condition_variable cv;
	std::thread worker;
	std::vector<PageVideo> wanted;
	std::vector<Slot> slots;
	std::vector<std::unique_ptr<VideoDecoder>> retired;
	bool quit = false;
	bool stopped = false;
};
