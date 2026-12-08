#include "setup/VideoPresets.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

static int failures = 0;

static void check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok) ++failures;
}

int main() {
	std::map<std::string, std::uintmax_t> sizes = {
		{"/v/a.mov", 100}, {"/w/a.mov", 100}, {"/x/a.mov", 200}, {"/v/b \"q\".mov", 300}};
	FileSize size = [&](const std::string& path) -> std::optional<std::uintmax_t> {
		auto it = sizes.find(path);
		if (it == sizes.end()) return std::nullopt;
		return it->second;
	};

	auto dir = std::filesystem::temp_directory_path() / "video-looper-presets-test";
	std::filesystem::remove_all(dir);
	auto file = dir / "nested" / "video-presets.json";

	{
		VideoPresets presets(file, size);
		check(!presets.find("/v/a.mov"), "1. a missing file loads as no presets");

		ParamBus values;
		values.setFloat("file_loop_start", 0.25f);
		values.setFloat("file_loop_length", 0.5f);
		values.setInt("record_blend_mode", 7);
		values.setBool("fx_enabled", true);
		values.setFloat("bpm", 90);
		check(presets.save("/v/a.mov", values) == PresetWrite::Written, "2. a Video with a size is saved");
		check(std::filesystem::exists(file), "2. saving writes the file at once");
		ParamBus other;
		other.setFloat("video_tx", -1.5f);
		presets.save("/v/b \"q\".mov", other);
		check(presets.save("/v/gone.mov", values) == PresetWrite::NoVideo,
		      "2. a Video whose size cannot be read is not saved");
	}
	{
		VideoPresets presets(file, size);
		const ParamBus* a = presets.find("/v/a.mov");
		check(a && a->getFloat("file_loop_start") == 0.25f && a->getFloat("file_loop_length") == 0.5f &&
		          a->getInt("record_blend_mode") == 7 && a->getBool("fx_enabled"),
		      "3. the preset controls come back from the file");
		check(a && a->getFloat("bpm") == 120.0f, "3. a control outside the preset is not kept");
		const ParamBus* b = presets.find("/v/b \"q\".mov");
		check(b && b->getFloat("video_tx") == -1.5f, "3. a filename with quotes comes back");
		check(presets.find("/w/a.mov") == a, "4. the same filename and size in another folder shares the preset");
		check(!presets.find("/x/a.mov"), "4. the same filename with another size has none");
		check(presets.forget("/w/a.mov") == PresetWrite::Written && !presets.find("/v/a.mov"),
		      "5. Forget removes the preset");
		check(presets.forget("/v/a.mov") == PresetWrite::Unchanged,
		      "5. forgetting a Video without a preset changes nothing");
	}
	{
		VideoPresets presets(file, size);
		check(!presets.find("/v/a.mov") && presets.find("/v/b \"q\".mov"), "5. Forget writes the file at once");
	}
	{
		std::ofstream(file) << "{not json";
		VideoPresets presets(file, size);
		check(!presets.find("/v/b \"q\".mov"), "6. a broken file loads as no presets");
		ParamBus values;
		presets.save("/v/a.mov", values);
		std::string broken;
		std::ifstream(file.string() + ".broken") >> broken;
		check(broken == "{not", "6. the first save moves the broken file aside instead of overwriting it");
		check(VideoPresets(file, size).find("/v/a.mov"), "6. and then writes the new preset");
	}
	{
		std::ofstream(file) << R"({"videos":[
			{"name":"a.mov","size":100,"controls":{"video_bars":1,"video_tx":0.5}},
			{"name":"b \"q\".mov","size":1e30,"controls":{"video_tx":1}},
			{"name":"b \"q\".mov","size":300.5,"controls":{"video_tx":1}},
			{"name":7,"size":300,"controls":{"video_tx":1}},
			{"name":"a.mov","size":200,"controls":{"video_tx":-2}}
		]})";
		VideoPresets presets(file, size);
		const ParamBus* a = presets.find("/v/a.mov");
		check(a && a->getFloat("video_tx") == 0.5f && a->getBool("video_bars"),
		      "8. a control of the wrong type is skipped and the rest of its preset loads");
		check(!presets.find("/v/b \"q\".mov"), "8. an entry whose size is not a whole number in range is skipped");
		const ParamBus* x = presets.find("/x/a.mov");
		check(x && x->getFloat("video_tx") == -2.0f, "8. the entries after a bad one still load");
	}
	{
		VideoPresets memory({}, size);
		ParamBus values;
		check(memory.save("/v/a.mov", values) == PresetWrite::Written && memory.find("/v/a.mov"),
		      "7. a store with no file keeps presets in memory");
	}

	{
		int reads = 0;
		std::map<std::string, std::uintmax_t> disk = {{"/v/a.mov", 100}};
		VideoPresets presets({}, [&](const std::string& path) -> std::optional<std::uintmax_t> {
			++reads;
			auto it = disk.find(path);
			if (it == disk.end()) return std::nullopt;
			return it->second;
		});
		presets.find("/off/gone.mov");
		presets.find("/off/gone.mov");
		check(reads == 1, "10. a size that cannot be read is not read again on every ask");
		presets.find("/v/a.mov");
		disk["/v/a.mov"] = 150;
		ParamBus values;
		values.setFloat("video_tx", 3);
		presets.save("/v/a.mov", values);
		disk["/v/a.mov"] = 100;
		presets.rereadSizes();
		check(!presets.find("/v/a.mov"),
		      "10. Save preset reads the size fresh, so a re-exported Video keys on its new size");
		disk["/v/a.mov"] = 150;
		check(!presets.find("/v/a.mov"), "10. the size stays known until it is read again");
		presets.rereadSizes();
		check(presets.find("/v/a.mov") && presets.forget("/v/a.mov") == PresetWrite::Written,
		      "10. after a reread the new size finds the preset");
	}
	{
		auto locked = dir / "locked";
		std::filesystem::create_directories(locked);
		VideoPresets presets(locked / "video-presets.json", size);
		ParamBus values;
		presets.save("/v/a.mov", values);
		std::filesystem::permissions(locked, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
		check(presets.save("/v/b \"q\".mov", values) == PresetWrite::Failed && !presets.find("/v/b \"q\".mov"),
		      "9. a save that does not reach the file reports it and keeps no preset");
		check(presets.forget("/v/a.mov") == PresetWrite::Failed && presets.find("/v/a.mov"),
		      "9. a Forget that does not reach the file reports it and keeps the preset");
		std::filesystem::permissions(locked, std::filesystem::perms::owner_all);
	}

	std::filesystem::remove_all(dir);
	std::printf("%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
	return failures ? 1 : 0;
}
