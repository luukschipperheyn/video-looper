#include "control/ConnectCard.hpp"
#include "control/Instrument.hpp"
#include "io/FolderList.hpp"
#include "setup/VideoPresets.hpp"
#include "ui/ParamBus.hpp"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;

static void check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok) ++failures;
}

struct FakeSource : SourcePort {
	void loadVideo(const std::string&, float, float) override {}
	void queueDub(const std::string&, float, float) override {}
	void primePage(const std::vector<PageVideo>&) override {}
	void loadWebcam(int) override {}
	void choose(SourceKind) override {}
	void setPlayback(bool, bool, float, float) override {}
	void restartFileAtLoopStart() override {}
	SourceStatus status() const override { return {}; }
};

struct Rig {
	ParamBus params;
	FakeSource source;
	FolderList folders;
	VideoPresets presets;
	Instrument instrument{params, source, folders, presets, {}};
	ConnectCard card;

	bool shown() const { return params.getBool("show_card"); }
	void frame(int clients) { card.frame(instrument, clients); }
};

int main() {
	{
		Rig rig;
		check(rig.shown(), "1. the card is on at launch");
		rig.frame(0);
		rig.frame(0);
		check(rig.shown(), "1. the card stays on while no browser has connected");
	}
	{
		Rig rig;
		rig.frame(0);
		rig.frame(1);
		check(!rig.shown(), "2. the first client turns the card off");
	}
	{
		Rig rig;
		rig.frame(1);
		rig.frame(0);
		check(!rig.shown(), "3. a disconnect does not bring the card back");
		rig.frame(1);
		check(!rig.shown(), "3. a reconnect leaves the card off");
	}
	{
		Rig rig;
		rig.frame(1);
		rig.instrument.toggle("show_card");
		check(rig.shown(), "4. the performer can show the card again after the first client");
		rig.frame(1);
		rig.frame(0);
		rig.frame(2);
		check(rig.shown(), "4. the card turns off only once: later clients leave it on");
	}
	{
		Rig rig;
		rig.instrument.toggle("show_card");
		check(!rig.shown(), "5. the performer can hide the card before any client");
		rig.frame(1);
		check(!rig.shown(), "5. the first client leaves a hidden card hidden");
		rig.instrument.toggle("show_card");
		rig.frame(1);
		check(rig.shown(), "5. the card shown after that first client stays on");
	}

	std::printf("%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
	return failures ? 1 : 0;
}
