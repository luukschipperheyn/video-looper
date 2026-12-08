#include "setup/VideoPresets.hpp"

#include "control/ControlTable.hpp"
#include "setup/ControlJson.hpp"
#include "util/Json.hpp"

namespace {

bool inPreset(const Control& c) {
	return c.preset == Preset::In;
}

// {"videos":[{"name":"a.mov","size":123,"controls":{...}}, ...]}
bool parsePresets(std::string_view text, std::map<std::pair<std::string, std::uintmax_t>, ParamBus>& out) {
	JsonReader in(text);
	bool ok = in.parseObject([&](const std::string& key) {
		if (key != "videos") return in.skipValue();
		return in.parseArray([&] {
			std::string name;
			double bytes = -1;
			ParamBus values;
			bool entry = in.parseObject([&](const std::string& field) {
				if (field == "name") return in.parseString(name);
				if (field == "size") return in.parseNumber(bytes);
				if (field != "controls") return in.skipValue();
				return in.parseObject([&](const std::string& control) {
					const Control* c = findControl(control);
					if (!c || !inPreset(*c)) return in.skipValue();
					return readControlJson(in, *c, values);
				});
			});
			if (!entry) return false;
			if (!name.empty() && bytes >= 0) out[{name, std::uintmax_t(bytes)}] = std::move(values);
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
	if (parsePresets(text, parsed)) presets = std::move(parsed);
}

std::optional<VideoPresets::Key> VideoPresets::keyOf(const std::string& path) const {
	std::string name = std::filesystem::path(path).filename().string();
	auto known = sizes.find(path);
	if (known != sizes.end()) return Key{name, known->second};
	std::optional<std::uintmax_t> bytes = size ? size(path) : std::nullopt;
	if (!bytes) return std::nullopt;
	sizes[path] = *bytes;
	return Key{name, *bytes};
}

const ParamBus* VideoPresets::find(const std::string& path) const {
	std::optional<Key> key = keyOf(path);
	if (!key) return nullptr;
	auto it = presets.find(*key);
	return it == presets.end() ? nullptr : &it->second;
}

bool VideoPresets::save(const std::string& path, const ParamBus& values) {
	std::optional<Key> key = keyOf(path);
	if (!key) return false;
	ParamBus kept;
	for (const Control& c : kControls)
		if (inPreset(c)) copyControl(c, values, kept);
	presets[*key] = std::move(kept);
	write();
	return true;
}

bool VideoPresets::forget(const std::string& path) {
	std::optional<Key> key = keyOf(path);
	if (!key || !presets.erase(*key)) return false;
	write();
	return true;
}

void VideoPresets::write() const {
	if (file.empty()) return;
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
	writeTextFile(file, out);
}
