#include "control/Instrument.hpp"

#include "control/ControlTable.hpp"
#include "io/FolderList.hpp"
#include "io/SourceLoad.hpp"
#include "io/VideoSource.hpp"
#include "setup/VideoPresets.hpp"
#include "ui/ParamBus.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>

namespace {

Outcome refused(const std::string& topic, const char* reason) {
	return {false, topic, reason};
}

const Control* controlOf(const std::string& name, ControlType type) {
	const Control* control = findControl(name);
	return control && control->type == type ? control : nullptr;
}

double clamped(const Control& c, double value) {
	return c.min < c.max ? std::clamp(value, double(c.min), double(c.max)) : value;
}

// The value of preset control c in preset, clamped to the table's range, as a number. A Bool is 0 or 1.
double presetValue(const Control& c, const ParamBus& preset) {
	switch (c.type) {
	case ControlType::Bool:
		return preset.getBool(c.name) ? 1 : 0;
	case ControlType::Int:
		return clamped(c, preset.getInt(c.name));
	default:
		return clamped(c, preset.getFloat(c.name));
	}
}

double currentValue(const Control& c, const ParamBus& params) {
	switch (c.type) {
	case ControlType::Bool:
		return params.getBool(c.name) ? 1 : 0;
	case ControlType::Int:
		return params.getInt(c.name);
	default:
		return params.getFloat(c.name);
	}
}

const ParamBus& tableDefaults() {
	static const ParamBus defaults;
	return defaults;
}

} // namespace

Instrument::Instrument(ParamBus& params, SourcePort& source, FolderList& folders, VideoPresets& presets, Tempo tempo)
	: params(params), source(source), folders(folders), presets(presets), tempo(std::move(tempo)) {}

Outcome Instrument::setSwitch(const std::string& name, bool on) {
	if (!controlOf(name, ControlType::Bool)) return refused(name, "bad value");
	if (name == "record_enabled" && on && params.getString("record_path").empty())
		return refused(name, "no export path");
	params.setBool(name, on);
	if (name == "video_aspect" && on) params.setFloat("video_sy", params.getFloat("video_sx"));
	if (name == "file_loop" || name == "file_paused") applyPlayback();
	return {};
}

Outcome Instrument::setNumber(const std::string& name, double value) {
	const Control* control = findControl(name);
	if (!control || (control->type != ControlType::Int && control->type != ControlType::Float) || !std::isfinite(value))
		return refused(name, "bad value");
	if (control->min < control->max) value = std::clamp(value, double(control->min), double(control->max));
	if (control->type == ControlType::Int) {
		int v = int(std::lround(value));
		if (name == "source_kind") {
			if (v == int(SourceKind::Webcam)) {
				chooseWebcam();
				return {};
			}
			params.setInt(name, v);
			if (v == int(SourceKind::File)) {
				std::string path = params.getString("file_path");
				if (source.status().kind != SourceKind::File && !path.empty()) loadVideo(path);
			} else {
				restoring.clear();
				source.choose(static_cast<SourceKind>(v));
			}
			return {};
		}
		params.setInt(name, v);
		if (name == "webcam_index" &&
		    (params.getInt("source_kind") == int(SourceKind::Webcam) || source.status().kind == SourceKind::Webcam)) {
			restoring.clear();
			source.loadWebcam(v);
		}
		return {};
	}
	float v = float(value);
	bool tempoChanged = name == "bpm" && v != params.getFloat("bpm");
	params.setFloat(name, v);
	if (tempoChanged && params.getBool("link_enabled") && tempo) tempo(v);
	if (name == "file_loop_start" || name == "file_loop_length") applyPlayback();
	return {};
}

Outcome Instrument::setText(const std::string& name, const std::string& text) {
	if (!controlOf(name, ControlType::String)) return refused(name, "bad value");
	if (name == "videos_folder") {
		if (!text.empty()) addFolder(text, scanVideos(text));
		return {};
	}
	params.setString(name, text);
	if (name == "file_path" && !text.empty()) loadVideo(text);
	return {};
}

Outcome Instrument::nudge(const std::string& name, double delta) {
	if (name == "source_kind") return refused(name, "bad value");
	const Control* control = findControl(name);
	if (!control || (control->type != ControlType::Int && control->type != ControlType::Float))
		return refused(name, "bad value");
	double current = control->type == ControlType::Int ? double(params.getInt(name)) : double(params.getFloat(name));
	return setNumber(name, current + delta);
}

Outcome Instrument::toggle(const std::string& name) {
	if (!controlOf(name, ControlType::Bool)) return refused(name, "bad value");
	return setSwitch(name, !params.getBool(name));
}

void Instrument::stepSourceKind(int delta) {
	if (delta == 0) return;
	int kind = params.getInt("source_kind");
	if (delta > 0) {
		if (kind == int(SourceKind::Webcam) || kind == int(SourceKind::Draw)) return;
		setNumber("source_kind", kind + 1);
		return;
	}
	if (kind == int(SourceKind::Draw))
		setNumber("source_kind", int(SourceKind::Black));
	else
		setNumber("source_kind", kind - 1);
}

void Instrument::panic() {
	params.setBool("arm_record", false);
	params.setBool("cue_active", false);
}

void Instrument::step(int delta) {
	std::string pick = stepVideo(currentVideos(), params.getString("file_path"), delta);
	if (!pick.empty()) loadVideo(pick);
}

void Instrument::prevVideo() {
	step(-1);
}

void Instrument::nextVideo() {
	step(+1);
}

void Instrument::randomVideo() {
	std::vector<std::string> videos = currentVideos();
	if (videos.empty()) return;
	size_t pick = size_t(std::chrono::steady_clock::now().time_since_epoch().count()) % videos.size();
	loadVideo(videos[pick]);
}

void Instrument::loadVideo(const std::string& path) {
	requestVideo(path, false);
}

void Instrument::requestVideo(const std::string& path, bool dub) {
	restoring.clear();
	PageVideo range = rangeOf(path);
	if (dub)
		source.queueDub(path, range.loopStart, range.loopLength);
	else
		source.loadVideo(path, range.loopStart, range.loopLength);
}

Outcome Instrument::loadVideoNamed(const std::string& name) {
	std::string path = videoByName(currentVideos(), name);
	if (path.empty()) return refused("source", "no such video");
	loadVideo(path);
	return {};
}

Outcome Instrument::dubVideoNamed(const std::string& name) {
	std::string path = videoByName(currentVideos(), name);
	if (path.empty()) return refused("source", "no such video");
	requestVideo(path, true);
	return {};
}

void Instrument::primePage(const std::vector<std::string>& names) {
	pageNames = names;
	primeVideos(videosByName(currentVideos(), names));
}

void Instrument::primeVideos(const std::vector<std::string>& paths) {
	std::vector<PageVideo> page;
	for (const std::string& path : paths)
		page.push_back(rangeOf(path));
	source.primePage(page);
}

void Instrument::reprimePage() {
	// The Source owns the live Video's decoder; opening it in the page too would run a second one beside it.
	std::string live = currentVideo();
	std::vector<std::string> paths = videosByName(currentVideos(), pageNames);
	paths.erase(std::remove(paths.begin(), paths.end(), live), paths.end());
	primeVideos(paths);
}

Outcome Instrument::chooseFolder(const std::string& path) {
	if (!folders.select(path)) return refused("folder", "no such folder");
	params.setString("videos_folder", path);
	params.setInt("videos_count", int(folders.current()->videos.size()));
	presets.rereadSizes();
	return {};
}

void Instrument::addFolder(const std::string& path, const std::vector<std::string>& videos) {
	folders.add({path, videos});
	chooseFolder(path);
}

void Instrument::chooseWebcam() {
	restoring.clear();
	source.loadWebcam(params.getInt("webcam_index"));
}

void Instrument::record(const SourceStatus& status) {
	if (!status.swapped) return;
	params.setInt("source_kind", int(status.kind));
	params.setString("file_path", status.path);
	if (status.kind == SourceKind::Webcam) params.setInt("webcam_index", status.webcamIndex);
	bool restored = !restoring.empty() && restoring == status.path;
	restoring.clear();
	if (status.kind != SourceKind::File) return;
	// A Video re-exported at the same path keys on its new size.
	presets.rereadSizes();
	if (!restored) applyPreset(status.path);
}

void Instrument::restartVideo() {
	if (params.getInt("file_run_mode") == 1 && params.getInt("source_kind") == int(SourceKind::File))
		source.restartFileAtLoopStart();
}

void Instrument::restoreSource() {
	applyPlayback();
	restoring.clear();
	int kind = params.getInt("source_kind");
	if (kind == int(SourceKind::File)) {
		std::string path = params.getString("file_path");
		if (path.empty()) return;
		source.loadVideo(path, params.getFloat("file_loop_start"), params.getFloat("file_loop_length"));
		restoring = path;
	} else if (kind == int(SourceKind::Webcam)) {
		source.loadWebcam(params.getInt("webcam_index"));
	} else {
		source.choose(static_cast<SourceKind>(kind));
	}
}

Outcome Instrument::savePreset() {
	std::string path = currentVideo();
	if (path.empty()) return refused("preset", "not a video");
	PresetWrite saved = presets.save(path, params);
	if (saved == PresetWrite::NoVideo) return refused("preset", "no such video");
	if (saved == PresetWrite::Failed) return refused("preset", "could not save");
	reprimePage();
	return {};
}

Outcome Instrument::forgetPreset() {
	std::string path = currentVideo();
	if (path.empty()) return refused("preset", "not a video");
	PresetWrite forgot = presets.forget(path);
	if (forgot == PresetWrite::Failed) return refused("preset", "could not save");
	if (forgot == PresetWrite::Written) reprimePage();
	return {};
}

bool Instrument::presetSaved() const {
	std::string path = currentVideo();
	return !path.empty() && presets.find(path);
}

bool Instrument::presetDirty() const {
	std::string path = currentVideo();
	if (path.empty()) return false;
	const ParamBus& preset = presetOf(path);
	for (const Control& c : kControls) {
		if (c.preset != Preset::In) continue;
		if (std::fabs(currentValue(c, params) - presetValue(c, preset)) > 1e-6) return true;
	}
	return false;
}

std::vector<std::string> Instrument::presetVideos() const {
	std::vector<std::string> names;
	for (const std::string& path : currentVideos())
		if (presets.find(path)) names.push_back(std::filesystem::path(path).filename().string());
	return names;
}

const ParamBus& Instrument::presetOf(const std::string& path) const {
	const ParamBus* preset = presets.find(path);
	return preset ? *preset : tableDefaults();
}

PageVideo Instrument::rangeOf(const std::string& path) const {
	const ParamBus& preset = presetOf(path);
	return {path, float(presetValue(*findControl("file_loop_start"), preset)),
	        float(presetValue(*findControl("file_loop_length"), preset))};
}

void Instrument::applyPreset(const std::string& path) {
	const ParamBus& preset = presetOf(path);
	for (const Control& c : kControls) {
		if (c.preset != Preset::In) continue;
		double v = presetValue(c, preset);
		if (c.type == ControlType::Bool)
			params.setBool(c.name, v != 0);
		else if (c.type == ControlType::Int)
			params.setInt(c.name, int(std::lround(v)));
		else
			params.setFloat(c.name, float(v));
	}
	applyPlayback();
}

void Instrument::applyPlayback() {
	source.setPlayback(params.getBool("file_loop"), params.getBool("file_paused"), params.getFloat("file_loop_start"),
	                   params.getFloat("file_loop_length"));
}

std::string Instrument::currentVideo() const {
	// The live Source, not the controls: they name a requested Video before it swaps in, and after a load fails.
	SourceStatus live = source.status();
	if (live.kind != SourceKind::File) return {};
	return live.path;
}

std::vector<std::string> Instrument::currentVideos() const {
	const PreparedFolder* folder = folders.current();
	return folder ? folder->videos : std::vector<std::string>{};
}
