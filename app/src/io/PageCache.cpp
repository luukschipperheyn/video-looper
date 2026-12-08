#include "io/PageCache.hpp"

#include "io/SourceLoad.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

bool same(float a, float b) {
	return std::fabs(a - b) < 1e-4f;
}

bool same(const PageVideo& a, const PageVideo& b) {
	return a.path == b.path && same(a.loopStart, b.loopStart) && same(a.loopLength, b.loopLength);
}

bool samePage(const std::vector<PageVideo>& a, const std::vector<PageVideo>& b) {
	return std::equal(a.begin(), a.end(), b.begin(), b.end(),
	                  [](const PageVideo& x, const PageVideo& y) { return same(x, y); });
}

bool contains(const std::vector<PageVideo>& videos, const PageVideo& video) {
	return std::any_of(videos.begin(), videos.end(), [&](const PageVideo& v) { return same(v, video); });
}

bool hasPath(const std::vector<PageVideo>& videos, const std::string& path) {
	return std::any_of(videos.begin(), videos.end(), [&](const PageVideo& v) { return v.path == path; });
}

} // namespace

PageCache::PageCache(std::function<std::unique_ptr<VideoDecoder>()> make) : makeDecoder(std::move(make)) {
	worker = std::thread(&PageCache::run, this);
}

PageCache::~PageCache() {
	shutdown();
}

void PageCache::shutdown() {
	{
		std::lock_guard<std::mutex> lock(mu);
		if (stopped) return;
		stopped = true;
		quit = true;
	}
	cv.notify_all();
	if (worker.joinable()) worker.join();
}

void PageCache::setPage(std::vector<PageVideo> videos) {
	std::vector<PageVideo> unique;
	for (PageVideo& video : videos) {
		if (!hasPath(unique, video.path)) unique.push_back(std::move(video));
	}
	{
		std::lock_guard<std::mutex> lock(mu);
		if (samePage(unique, wanted)) return;
		wanted = std::move(unique);
		std::vector<Slot> stay;
		for (Slot& slot : slots) {
			if (contains(wanted, slot.video))
				stay.push_back(std::move(slot));
			else if (slot.source)
				retired.push_back(std::move(slot.source));
		}
		slots = std::move(stay);
	}
	cv.notify_one();
}

std::unique_ptr<VideoDecoder> PageCache::take(const std::string& path, float start, float length,
                                              std::vector<unsigned char>& frame, int& w, int& h) {
	std::lock_guard<std::mutex> lock(mu);
	PageVideo asked{path, start, length};
	auto it = std::find_if(slots.begin(), slots.end(),
	                       [&](const Slot& slot) { return slot.ready && slot.source && same(slot.video, asked); });
	if (it == slots.end()) return nullptr;
	std::unique_ptr<VideoDecoder> out = std::move(it->source);
	frame = std::move(it->frame);
	w = it->w;
	h = it->h;
	slots.erase(it);
	// The caller now owns this decoder. Leave it out of the page so it is not opened again beside the live one.
	wanted.erase(std::remove_if(wanted.begin(), wanted.end(), [&](const PageVideo& v) { return v.path == path; }),
	             wanted.end());
	return out;
}

void PageCache::retire(std::unique_ptr<VideoDecoder> src) {
	if (!src) return;
	{
		std::lock_guard<std::mutex> lock(mu);
		retired.push_back(std::move(src));
	}
	cv.notify_one();
}

bool PageCache::missing() const {
	return !nextMissing().path.empty();
}

PageVideo PageCache::nextMissing() const {
	for (const PageVideo& video : wanted) {
		bool have = false;
		for (const Slot& slot : slots)
			have = have || same(slot.video, video);
		if (!have) return video;
	}
	return {""};
}

void PageCache::run() {
	for (;;) {
		PageVideo video{""};
		std::vector<std::unique_ptr<VideoDecoder>> trash;
		{
			std::unique_lock<std::mutex> lock(mu);
			cv.wait(lock, [&] { return quit || !retired.empty() || missing(); });
			if (quit) {
				for (Slot& slot : slots)
					if (slot.source) trash.push_back(std::move(slot.source));
				slots.clear();
			}
			for (auto& held : retired)
				trash.push_back(std::move(held));
			retired.clear();
			if (!quit) {
				video = nextMissing();
			}
		}
		for (auto& held : trash)
			if (held) held->stop();
		if (quit) return;
		if (video.path.empty()) continue;
		const std::string& path = video.path;

		std::unique_ptr<VideoDecoder> src = makeDecoder();
		std::vector<unsigned char> frame;
		int w = 0;
		int h = 0;
		bool ok = src->startFile(path);
		if (ok) {
			LoopRange range = loopRange(video.loopStart, video.loopLength);
			src->setLoopRange(range.start, range.end);
			ok = src->copyFrame(frame, w, h);
		}
		if (!ok) src->stop();

		bool discard = false;
		{
			std::lock_guard<std::mutex> lock(mu);
			bool wantedStill = contains(wanted, video);
			auto existing =
				std::find_if(slots.begin(), slots.end(), [&](const Slot& slot) { return slot.video.path == path; });
			if (quit || !wantedStill || existing != slots.end())
				discard = true;
			else {
				Slot slot;
				slot.video = video;
				if (ok) slot.source = std::move(src);
				slot.frame = std::move(frame);
				slot.w = w;
				slot.h = h;
				slot.ready = ok;
				slot.failed = !ok;
				slots.push_back(std::move(slot));
			}
		}
		if (discard && src) src->stop();
	}
}
