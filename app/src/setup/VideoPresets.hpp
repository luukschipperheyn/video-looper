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

// What a save or Forget did to the presets.
enum class PresetWrite { Written, Unchanged, NoVideo, Failed };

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
	// Stores the preset controls in values for the Video at path, and writes the file. NoVideo when the Video's
	// size cannot be read. Failed when the file cannot be written; the presets then stay as they were.
	PresetWrite save(const std::string& path, const ParamBus& values);
	// Removes the Video's preset and writes the file. Unchanged when it had none. Failed as for save.
	PresetWrite forget(const std::string& path);
	// Forgets the sizes read so far, so the next ask reads them from disk again.
	void rereadSizes();

private:
	using Key = std::pair<std::string, std::uintmax_t>;
	// fresh reads the size from disk even when it is known.
	std::optional<Key> keyOf(const std::string& path, bool fresh = false) const;
	// False when the file is not written.
	bool write();

	std::filesystem::path file;
	FileSize size;
	std::map<Key, ParamBus> presets;
	// The file exists but did not parse.
	bool broken = false;
	// Each Video's size, or nothing when it cannot be read, kept until rereadSizes: the Web interface asks for
	// every Video in the folder each frame. Save and Forget read it fresh.
	mutable std::unordered_map<std::string, std::optional<std::uintmax_t>> sizes;
};
