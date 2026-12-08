#include "setup/VideoPresets.hpp"

#include "control/ControlTable.hpp"
#include "setup/ControlJson.hpp"
#include "util/Json.hpp"

#include <cmath>
#include <limits>

namespace {

bool inPreset(const Control& c) {
	return c.preset == Preset::In;
}

// A size in bytes, or nothing when bytes is not a whole number the key can hold.
std::optional<std::uintmax_t> wholeSize(double bytes) {
	if (bytes < 0 || bytes != std::floor(bytes) || bytes >= double(std::numeric_limits<std::uintmax_t>::max()))
		return std::nullopt;
	return std::uintmax_t(bytes);
}

// {"videos":[{"name":"a.mov","size":123,"controls":{...}}, ...]}
// An entry without a name or a whole size is skipped, and so is a control whose value has the wrong type, so one
// bad entry does not lose the others. False when the text is not JSON of that shape.
bool parsePresets(std::string_view text, std::map<std::pair<std::string, std::uintmax_t>, ParamBus>& out) {
	JsonReader in(text);
	bool ok = in.parseObject([&](const std::string& key) {
		if (key != "videos") return in.skipValue();
		return in.parseArray([&] {
			std::string name;
			std::optional<std::uintmax_t> bytes;
			ParamBus values;
			bool entry = in.parseObject([&](const std::string& field) {
				if (field == "name") return in.peek('"') ? in.parseString(name) : in.skipValue();
				if (field == "size") {
					double number;
					if (!in.parseNumber(number)) return in.skipValue();
					bytes = wholeSize(number);
					return true;
				}
				if (field != "controls") return in.skipValue();
				return in.parseObject([&](const std::string& control) {
					const Control* c = findControl(control);
					if (!c || !inPreset(*c)) return in.skipValue();
					return readControlJson(in, *c, values) || in.skipValue();
				});
			});
			if (!entry) return false;
			if (!name.empty() && bytes) out[{name, *bytes}] = std::move(values);
			return true;
		});
	});
	return ok && in.done();
}

} // namespace

std::optional<std::uintmax_t> fileSizeOnDisk(const std::string& path) {
	std::error_code ec;
	std::uintmax_t bytes = std::filesystem::file_size(path, ec);
	if (ec) return std::nullopt;
	return bytes;
}

VideoPresets::VideoPresets(std::filesystem::path path, FileSize sizeOf)
	: file(std::move(path)), size(std::move(sizeOf)) {
	std::string text;
	if (file.empty() || !readTextFile(file, text)) return;
	std::map<Key, ParamBus> parsed;
	if (parsePresets(text, parsed))
		presets = std::move(parsed);
	else
		broken = true;
}

std::optional<VideoPresets::Key> VideoPresets::keyOf(const std::string& path, bool fresh) const {
	auto known = sizes.find(path);
	if (fresh || known == sizes.end()) known = sizes.insert_or_assign(path, size ? size(path) : std::nullopt).first;
	if (!known->second) return std::nullopt;
	return Key{std::filesystem::path(path).filename().string(), *known->second};
}

void VideoPresets::rereadSizes() {
	sizes.clear();
}

const ParamBus* VideoPresets::find(const std::string& path) const {
	std::optional<Key> key = keyOf(path);
	if (!key) return nullptr;
	auto it = presets.find(*key);
	return it == presets.end() ? nullptr : &it->second;
}

PresetWrite VideoPresets::save(const std::string& path, const ParamBus& values) {
	std::optional<Key> key = keyOf(path, true);
	if (!key) return PresetWrite::NoVideo;
	ParamBus kept;
	for (const Control& c : kControls)
		if (inPreset(c)) copyControl(c, values, kept);
	std::map<Key, ParamBus> before = presets;
	presets[*key] = std::move(kept);
	if (write()) return PresetWrite::Written;
	presets = std::move(before);
	return PresetWrite::Failed;
}

PresetWrite VideoPresets::forget(const std::string& path) {
	std::optional<Key> key = keyOf(path, true);
	if (!key) return PresetWrite::NoVideo;
	auto it = presets.find(*key);
	if (it == presets.end()) return PresetWrite::Unchanged;
	ParamBus removed = std::move(it->second);
	presets.erase(it);
	if (write()) return PresetWrite::Written;
	presets[*key] = std::move(removed);
	return PresetWrite::Failed;
}

bool VideoPresets::write() {
	if (file.empty()) return true;
	if (broken) {
		// Keep the file that did not parse for the performer to repair, instead of writing over it.
		std::error_code ec;
		std::filesystem::path aside = file;
		aside += ".broken";
		std::filesystem::rename(file, aside, ec);
		if (ec) return false;
		broken = false;
	}
	std::string out = "{\"videos\":[";
	bool first = true;
	for (const auto& [key, values] : presets) {
		out += first ? "\n" : ",\n";
		first = false;
		out += "{\"name\":" + jsonString(key.first) + ",\"size\":" + std::to_string(key.second) + ",\"controls\":{";
		bool firstControl = true;
		for (const Control& c : kControls) {
			if (!inPreset(c)) continue;
			if (!firstControl) out += ',';
			firstControl = false;
			out += controlJson(c, values);
		}
		out += "}}";
	}
	out += "\n]}\n";
	return writeTextFile(file, out);
}
