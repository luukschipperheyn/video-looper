#pragma once

#include "ui/ParamBus.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

// The size of the file at path in bytes, or nothing when it cannot be read.
using FileSize = std::function<std::optional<std::uintmax_t>(const std::string& path)>;
std::optional<std::uintmax_t> fileSizeOnDisk(const std::string& path);

// The Video presets: the controls the control table marks Preset::In, saved per Video. A Video is known by its
// filename and its size in bytes, so the same file in two folders shares a preset and a copied folder keeps its
// presets.
class VideoPresets {
public:
	// Reads file. A missing or broken file is no presets; the first write moves a broken file aside to
	// video-presets.json.broken. A bad entry or control in the file is skipped. An empty file path keeps the
	// presets in memory only.
	explicit VideoPresets(std::filesystem::path file = {}, FileSize size = fileSizeOnDisk);

	// The preset of the Video at path, or null. Only its preset controls count; the others hold their defaults.
	const ParamBus* find(const std::string& path) const;
	// Stores the preset controls in values for the Video at path, and writes the file. False when the Video's
	// size cannot be read.
	bool save(const std::string& path, const ParamBus& values);
	// Removes the Video's preset and writes the file. False when it had none.
	bool forget(const std::string& path);

private:
	using Key = std::pair<std::string, std::uintmax_t>;
	std::optional<Key> keyOf(const std::string& path) const;
	void write();

	std::filesystem::path file;
	FileSize size;
	std::map<Key, ParamBus> presets;
	// The file exists but did not parse.
	bool broken = false;
	// A Video's size is read once; the Web interface asks for every Video in the folder each frame.
	mutable std::unordered_map<std::string, std::uintmax_t> sizes;
};
