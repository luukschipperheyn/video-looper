#include "setup/SetupStore.hpp"

#include "control/ControlTable.hpp"
#include "setup/ControlJson.hpp"
#include "util/Json.hpp"

#include <algorithm>
#include <utility>

namespace {

bool saved(const Control& c) {
	return c.keep == Keep::Saved;
}

std::string canonicalSetup(const PerformanceSetup& setup) {
	std::string out = "{";
	for (const Control& c : kControls) {
		if (!saved(c)) continue;
		out += controlJson(c, setup.values);
		out += ',';
	}
	out += "\"folders\":[";
	for (size_t i = 0; i < setup.folders.size(); ++i)
		out += (i ? "," : "") + jsonString(setup.folders[i]);
	out += "]}\n";
	return out;
}

bool parseSetup(std::string_view text, PerformanceSetup& setup) {
	JsonReader in(text);
	bool ok = in.parseObject([&](const std::string& key) {
		if (key == "folders") {
			setup.folders.clear();
			return in.parseArray([&] {
				std::string path;
				if (!in.parseString(path)) return false;
				setup.folders.push_back(std::move(path));
				return true;
			});
		}
		const Control* control = findControl(key);
		if (!control || !saved(*control)) return in.skipValue();
		return readControlJson(in, *control, setup.values);
	});
	return ok && in.done();
}

bool directory(const std::string& path) {
	std::error_code ec;
	return std::filesystem::is_directory(path, ec);
}

} // namespace

// Copies the Saved controls from one bus to another.
static void copySaved(const ParamBus& from, ParamBus& to) {
	for (const Control& c : kControls)
		if (saved(c)) copyControl(c, from, to);
}

PerformanceSetup captureSetup(const ParamBus& params, const FolderList& folders) {
	PerformanceSetup setup;
	copySaved(params, setup.values);
	setup.folders = folders.paths();
	return setup;
}

void applySetup(ParamBus& params, const PerformanceSetup& setup) {
	copySaved(setup.values, params);
	for (const Control& c : kControls)
		if (c.keep == Keep::StartsOff) params.setBool(c.name, c.def != 0.0f);
}

bool writeSetup(const std::filesystem::path& path, const PerformanceSetup& setup) {
	return writeTextFile(path, canonicalSetup(setup));
}

bool readSetup(const std::filesystem::path& path, PerformanceSetup& setup) {
	std::string text;
	if (!readTextFile(path, text)) return false;
	PerformanceSetup parsed;
	if (!parseSetup(text, parsed)) return false;
	setup = std::move(parsed);
	return true;
}

RestoredFolders restoreFolders(const PerformanceSetup& setup) {
	RestoredFolders out;
	for (const std::string& path : setup.folders)
		if (directory(path)) out.paths.push_back(path);
	std::string current = setup.values.getString("videos_folder");
	if (!current.empty() && directory(current)) {
		if (std::find(out.paths.begin(), out.paths.end(), current) == out.paths.end()) out.paths.push_back(current);
		out.current = current;
	}
	return out;
}

SetupSaver::SetupSaver(std::filesystem::path path, double quietSeconds) : file(std::move(path)), quiet(quietSeconds) {}

void SetupSaver::settle(const PerformanceSetup& setup) {
	saved = canonicalSetup(setup);
	pending = saved;
	waiting = false;
}

void SetupSaver::observe(const PerformanceSetup& setup, double nowSeconds) {
	std::string now = canonicalSetup(setup);
	if (now != pending) {
		pending = std::move(now);
		since = nowSeconds;
		waiting = true;
	}
	if (!waiting || pending == saved || nowSeconds - since < quiet) return;
	if (writeTextFile(file, pending)) {
		saved = pending;
		waiting = false;
	}
}

void SetupSaver::flush() {
	if (pending == saved) return;
	if (writeTextFile(file, pending)) {
		saved = pending;
		waiting = false;
	}
}
