// PROTOTYPE — throwaway, not for main. See PrototypeNativeUi.hpp for the question and the variants.
#import <Cocoa/Cocoa.h>

#include "ui/PrototypeNativeUi.hpp"

#include "buffer/RingBuffer.hpp"
#include "control/Instrument.hpp"
#include "imgui.h"
#include "io/FolderList.hpp"
#include "io/SourceController.hpp"
#include "link/LinkBridge.hpp"
#include "remote/QrCode.hpp"
#include "remote/WebInterface.hpp"
#include "ui/ControlsPanel.hpp"
#include "ui/ParamBus.hpp"
#include "util/MacFileDialog.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace {

const char* kKeys[] = {"0", "A", "B", "C"};
const char* kNames[] = {"Current", "Setup panel", "Menu bar + connect card", "Pre-show screen"};
constexpr int kCount = 4;

struct Ctx {
	const ParamBus* params = nullptr;
	Instrument* instrument = nullptr;
	const LinkBridge* link = nullptr;
	const WebInterface* web = nullptr;
	const FolderList* folders = nullptr;
};
Ctx ctx;

std::string folderName(const std::string& p) {
	std::string n = std::filesystem::path(p).filename().string();
	return n.empty() ? p : n;
}

void addFolderDialog() {
	Instrument* inst = ctx.instrument;
	macOpenDirectoryDialogAsync("Add Videos Folder", [inst](std::string fp) {
		if (!fp.empty()) inst->addFolder(fp, scanVideos(fp));
	});
}

void exportToDialog() {
	Instrument* inst = ctx.instrument;
	macSaveFileDialogAsync("Export To", "looper.mov", [inst](std::string p) {
		if (!p.empty()) inst->setText("record_path", p);
	});
}

// Draws the QR for url at the cursor (or at origin when given). Returns its side.
float drawQr(ImDrawList* draw, ImVec2 origin, float cell, const std::string& url) {
	static std::string qrUrl;
	static std::vector<std::vector<bool>> qr;
	if (url != qrUrl) {
		qrUrl = url;
		qr = qrEncode(url);
	}
	if (qr.empty()) return 0;
	const float quiet = 4.0f;
	const float side = cell * (float(qr.size()) + 2.0f * quiet);
	draw->AddRectFilled(origin, ImVec2(origin.x + side, origin.y + side), IM_COL32_WHITE);
	for (size_t y = 0; y < qr.size(); ++y)
		for (size_t x = 0; x < qr.size(); ++x) {
			if (!qr[y][x]) continue;
			ImVec2 p(origin.x + (float(x) + quiet) * cell, origin.y + (float(y) + quiet) * cell);
			draw->AddRectFilled(p, ImVec2(p.x + cell, p.y + cell), IM_COL32_BLACK);
		}
	return side;
}

void qrWidget(float cell) {
	std::string url = ctx.web->url();
	float side = drawQr(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), cell, url);
	ImGui::Dummy(ImVec2(side, side));
}

const ImVec4 kGreen(0.35f, 0.85f, 0.45f, 1);
const ImVec4 kAmber(0.95f, 0.70f, 0.25f, 1);
const ImVec4 kRed(0.95f, 0.35f, 0.35f, 1);
const ImVec4 kDim(0.6f, 0.6f, 0.65f, 1);

void ipadStatusLine() {
	int clients = ctx.web->clientCount();
	if (!ctx.web->enabled())
		ImGui::TextColored(kRed, "(!) Web interface could not start");
	else if (clients > 0)
		ImGui::TextColored(kGreen, "(*) %d iPad%s connected", clients, clients == 1 ? "" : "s");
	else
		ImGui::TextColored(kAmber, "( ) Waiting for an iPad");
}

void urlRow() {
	std::string url = ctx.web->url();
	ImGui::TextUnformatted(url.c_str());
	ImGui::SameLine();
	if (ImGui::SmallButton("Copy")) ImGui::SetClipboardText(url.c_str());
}

void folderRows() {
	const ParamBus& params = *ctx.params;
	for (const std::string& p : ctx.folders->paths()) {
		std::string label = folderName(p) + "###" + p;
		bool chosen = p == params.getString("videos_folder");
		if (ImGui::Selectable(label.c_str(), chosen)) ctx.instrument->chooseFolder(p);
		if (chosen) {
			ImGui::SameLine();
			ImGui::TextColored(kDim, "%d Videos", params.getInt("videos_count"));
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", p.c_str());
	}
	if (ctx.folders->paths().empty()) ImGui::TextColored(kDim, "No Videos folder yet");
	if (ImGui::Button("Add Videos Folder...")) addFolderDialog();
}

void exportRows() {
	std::string path = ctx.params->getString("record_path");
	ImGui::TextColored(path.empty() ? kAmber : kDim, "%s", path.empty() ? "No export file chosen" : path.c_str());
	if (ImGui::Button("Export To...")) exportToDialog();
	ImGui::SameLine();
	ImGui::TextColored(kDim, "start/stop on the iPad");
}

void toggle(const char* label, const char* name) {
	bool on = ctx.params->getBool(name);
	if (ImGui::Checkbox(label, &on)) ctx.instrument->setSwitch(name, on);
}

void linkRows() {
	toggle("Ableton Link", "link_enabled");
	if (ctx.params->getBool("link_enabled")) {
		ImGui::SameLine();
		ImGui::TextColored(kDim, "%d peer%s", ctx.link->getNumPeers(), ctx.link->getNumPeers() == 1 ? "" : "s");
		toggle("Start/Stop sync", "link_startstop");
		int q = int(ctx.params->getFloat("quantum"));
		if (ImGui::SliderInt("Quantum", &q, 1, 16)) ctx.instrument->setNumber("quantum", q);
	}
	if (!ctx.link->isAvailable()) ImGui::TextColored(kDim, "(Link not compiled in)");
}

void displayRows() {
	toggle("Preview in a corner", "show_preview");
	if (ctx.params->getBool("show_preview")) {
		float s = ctx.params->getFloat("preview_scale");
		if (ImGui::SliderFloat("Preview size", &s, 0.1f, 0.6f, "%.2f")) ctx.instrument->setNumber("preview_scale", s);
	}
	toggle("Preview in its own window", "preview_window");
	toggle("Playheads", "show_playheads");
}

// ---------- A: one compact window with only the Mac-only things ----------

void variantA(float dt) {
	if (!ctx.params->getBool("show_ui")) return;
	ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - 360, vp->Pos.y + 20), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(340, 0), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Mac setup  (U hides)", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::End();
		return;
	}
	ipadStatusLine();
	urlRow();
	if (ImGui::TreeNodeEx("QR code", ctx.web->clientCount() == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
		qrWidget(4.0f);
		ImGui::TreePop();
	}

	ImGui::SeparatorText("Videos folders");
	folderRows();

	ImGui::SeparatorText("Export");
	exportRows();

	ImGui::SeparatorText("Ableton Link");
	linkRows();

	ImGui::SeparatorText("This screen");
	displayRows();

	if (ImGui::TreeNode("Advanced")) {
		toggle("URL token", "ipad_token");
		float ms = ctx.params->getFloat("silence_ms");
		if (ImGui::SliderFloat("Silence window (ms)", &ms, 50, 2000, "%.0f")) ctx.instrument->setNumber("silence_ms", ms);
		ImGui::TextColored(kDim, "%.0f fps", 1.0f / std::max(1e-6f, dt));
		ImGui::TreePop();
	}
	ImGui::End();
}

// ---------- B: macOS menus + a connect card on the Program ----------

std::vector<std::function<void()>> actions;
std::vector<std::function<int()>> states;          // -1: no checkmark
std::vector<std::function<std::string()>> titles;  // empty: fixed title
std::vector<NSMenuItem*> installed;

} // namespace

@interface ProtoMenuTarget : NSObject <NSMenuDelegate>
@end

@implementation ProtoMenuTarget
- (void)fire:(NSMenuItem*)item {
	if (item.tag >= 0 && item.tag < (NSInteger)actions.size() && actions[item.tag]) actions[item.tag]();
}
- (void)chooseFolder:(NSMenuItem*)item {
	ctx.instrument->chooseFolder(std::string([(NSString*)item.representedObject UTF8String]));
}
- (BOOL)validateMenuItem:(NSMenuItem*)item {
	if (item.action == @selector(chooseFolder:)) {
		item.state = ctx.params->getString("videos_folder") == [(NSString*)item.representedObject UTF8String]
		                 ? NSControlStateValueOn
		                 : NSControlStateValueOff;
		return YES;
	}
	NSInteger t = item.tag;
	if (t < 0 || t >= (NSInteger)actions.size()) return YES;
	if (states[t]) item.state = states[t]() ? NSControlStateValueOn : NSControlStateValueOff;
	if (titles[t]) item.title = [NSString stringWithUTF8String:titles[t]().c_str()];
	return actions[t] != nullptr;
}
- (void)menuNeedsUpdate:(NSMenu*)menu {
	[menu removeAllItems];
	for (const std::string& p : ctx.folders->paths()) {
		NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:[NSString stringWithUTF8String:folderName(p).c_str()]
		                                              action:@selector(chooseFolder:)
		                                       keyEquivalent:@""];
		item.target = self;
		item.representedObject = [NSString stringWithUTF8String:p.c_str()];
		[menu addItem:item];
	}
	if (ctx.folders->paths().empty()) [menu addItemWithTitle:@"No Videos folder yet" action:nil keyEquivalent:@""];
}
@end

namespace {

ProtoMenuTarget* target = nil;

NSMenuItem* item(NSMenu* menu, const char* title, NSString* key, std::function<void()> act,
                 std::function<int()> state = nullptr, std::function<std::string()> title2 = nullptr,
                 NSEventModifierFlags mods = NSEventModifierFlagCommand) {
	NSMenuItem* it = [[NSMenuItem alloc] initWithTitle:[NSString stringWithUTF8String:title]
	                                            action:@selector(fire:)
	                                     keyEquivalent:key ? key : @""];
	it.keyEquivalentModifierMask = mods;
	it.target = target;
	it.tag = (NSInteger)actions.size();
	actions.push_back(std::move(act));
	states.push_back(std::move(state));
	titles.push_back(std::move(title2));
	[menu addItem:it];
	return it;
}

NSMenu* topMenu(const char* title) {
	NSString* t = [NSString stringWithUTF8String:title];
	NSMenu* menu = [[NSMenu alloc] initWithTitle:t];
	menu.autoenablesItems = YES;
	NSMenuItem* top = [[NSMenuItem alloc] initWithTitle:t action:nil keyEquivalent:@""];
	top.submenu = menu;
	[[NSApp mainMenu] addItem:top];
	installed.push_back(top);
	return menu;
}

void installMenus() {
	if (!installed.empty() || ![NSApp mainMenu]) return;
	if (!target) target = [ProtoMenuTarget new];
	auto sw = [](const char* name) { return [name] { ctx.instrument->toggle(name); }; };
	auto on = [](const char* name) { return [name] { return int(ctx.params->getBool(name)); }; };

	NSMenu* looper = topMenu("Looper");
	item(looper, "", nil, nullptr, nullptr, [] {
		int n = ctx.web->clientCount();
		return n > 0 ? "● " + std::to_string(n) + " iPad connected" : std::string("○ Waiting for an iPad");
	});
	item(looper, "Copy Web interface URL", @"c", [] { ImGui::SetClipboardText(ctx.web->url().c_str()); }, nullptr,
	     nullptr, NSEventModifierFlagCommand | NSEventModifierFlagShift);
	item(looper, "Show Connect Card", @"k", sw("show_ui"), on("show_ui"));
	[looper addItem:[NSMenuItem separatorItem]];
	item(looper, "Add Videos Folder…", @"o", addFolderDialog);
	NSMenuItem* folderItem = [[NSMenuItem alloc] initWithTitle:@"Videos Folder" action:nil keyEquivalent:@""];
	NSMenu* folderMenu = [[NSMenu alloc] initWithTitle:@"Videos Folder"];
	folderMenu.delegate = target;
	folderItem.submenu = folderMenu;
	[looper addItem:folderItem];
	[looper addItem:[NSMenuItem separatorItem]];
	item(looper, "Export To…", @"e", exportToDialog, nullptr, nullptr,
	     NSEventModifierFlagCommand | NSEventModifierFlagShift);
	item(looper, "", nil, nullptr, nullptr, [] {
		std::string p = ctx.params->getString("record_path");
		return p.empty() ? std::string("   no export file") : "   " + folderName(p);
	});
	[looper addItem:[NSMenuItem separatorItem]];
	item(looper, "Require URL Token", nil, sw("ipad_token"), on("ipad_token"));

	NSMenu* link = topMenu("Link");
	item(link, "Ableton Link", @"l", sw("link_enabled"), on("link_enabled"));
	item(link, "", nil, nullptr, nullptr,
	     [] { return "   " + std::to_string(ctx.link->getNumPeers()) + " peers"; });
	item(link, "Start/Stop Sync", nil, sw("link_startstop"), on("link_startstop"));
	[link addItem:[NSMenuItem separatorItem]];
	for (int q : {1, 2, 4, 8, 16})
		item(link, ("Quantum " + std::to_string(q)).c_str(), nil, [q] { ctx.instrument->setNumber("quantum", q); },
		     [q] { return int(int(ctx.params->getFloat("quantum")) == q); });

	NSMenu* display = topMenu("Display");
	item(display, "Preview in a Corner", @"p", sw("show_preview"), on("show_preview"));
	item(display, "Preview in Its Own Window", nil, sw("preview_window"), on("preview_window"));
	item(display, "Playheads", nil, sw("show_playheads"), on("show_playheads"));
}

void uninstallMenus() {
	for (NSMenuItem* top : installed)
		[[NSApp mainMenu] removeItem:top];
	installed.clear();
	actions.clear();
	states.clear();
	titles.clear();
}

void variantB() {
	installMenus();
	if (!ctx.params->getBool("show_ui")) return;
	ImGuiViewport* vp = ImGui::GetMainViewport();
	ImDrawList* fg = ImGui::GetForegroundDrawList();
	int clients = ctx.web->clientCount();
	if (clients == 0) {
		// The connect card, centred on the Program until an iPad joins.
		std::string url = ctx.web->url();
		const float cell = 6.0f;
		const float qrSide = cell * 41.0f; // close enough for layout
		const float pad = 24.0f;
		const float w = std::max(qrSide, ImGui::CalcTextSize(url.c_str()).x) + pad * 2, h = qrSide + pad * 2 + 70;
		ImVec2 c(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f);
		ImVec2 a(c.x - w * 0.5f, c.y - h * 0.5f), b(c.x + w * 0.5f, c.y + h * 0.5f);
		fg->AddRectFilled(a, b, IM_COL32(20, 20, 24, 235), 14.0f);
		drawQr(fg, ImVec2(c.x - qrSide * 0.5f, a.y + pad), cell, url);
		fg->AddText(ImVec2(a.x + pad, a.y + pad + qrSide + 10), IM_COL32(240, 240, 240, 255),
		            "Scan with the iPad to play");
		fg->AddText(ImVec2(a.x + pad, a.y + pad + qrSide + 32), IM_COL32(160, 160, 170, 255), url.c_str());
		fg->AddText(ImVec2(a.x + pad, a.y + pad + qrSide + 50), IM_COL32(120, 120, 130, 255),
		            "Folders, Export, Link: menu bar.  Cmd-K hides.");
	} else {
		std::string s = "iPad connected  |  Link " + std::to_string(ctx.link->getNumPeers()) + "  |  " +
		                folderName(ctx.params->getString("videos_folder"));
		ImVec2 p(vp->Pos.x + 12, vp->Pos.y + 12);
		ImVec2 sz = ImGui::CalcTextSize(s.c_str());
		fg->AddRectFilled(ImVec2(p.x - 8, p.y - 5), ImVec2(p.x + sz.x + 8, p.y + sz.y + 5), IM_COL32(0, 0, 0, 150), 10);
		fg->AddText(p, IM_COL32(120, 230, 140, 255), s.c_str());
	}
}

// ---------- C: a pre-show setup screen, then a clean Program ----------

void variantC() {
	ImGuiViewport* vp = ImGui::GetMainViewport();
	bool setup = ctx.params->getBool("show_ui");
	int clients = ctx.web->clientCount();
	if (!setup) {
		ImDrawList* fg = ImGui::GetForegroundDrawList();
		ImVec2 dot(vp->Pos.x + vp->Size.x - 16, vp->Pos.y + 16);
		fg->AddCircleFilled(dot, 5.0f, clients > 0 ? IM_COL32(90, 220, 110, 220) : IM_COL32(240, 80, 80, 255));
		if (clients == 0) {
			std::string s = "iPad disconnected - keys still work.  " + ctx.web->url() + "   (U: setup)";
			ImVec2 sz = ImGui::CalcTextSize(s.c_str());
			ImVec2 p(vp->Pos.x + (vp->Size.x - sz.x) * 0.5f, vp->Pos.y + 12);
			fg->AddRectFilled(ImVec2(p.x - 12, p.y - 6), ImVec2(p.x + sz.x + 12, p.y + sz.y + 6),
			                  IM_COL32(150, 30, 30, 220), 8);
			fg->AddText(p, IM_COL32_WHITE, s.c_str());
		}
		return;
	}
	ImGui::SetNextWindowPos(vp->Pos);
	ImGui::SetNextWindowSize(vp->Size);
	ImGui::SetNextWindowBgAlpha(0.88f);
	ImGui::Begin("##preshow", nullptr,
	             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
	                 ImGuiWindowFlags_NoBringToFrontOnFocus);
	ImGui::SetWindowFontScale(1.25f);
	const float contentW = std::min(vp->Size.x - 40.0f, 1000.0f);
	ImGui::SetCursorPos(ImVec2((vp->Size.x - contentW) * 0.5f, 40));
	ImGui::BeginGroup();
	ImGui::Text("Before the set");
	ImGui::TextColored(kDim, "Everything else is on the iPad.");
	ImGui::Dummy(ImVec2(0, 12));

	bool haveFolder = !ctx.folders->paths().empty();
	bool haveIpad = clients > 0;
	bool haveExport = !ctx.params->getString("record_path").empty();
	if (ImGui::BeginTable("steps", 3, ImGuiTableFlags_BordersInnerV, ImVec2(contentW, 0))) {
		ImGui::TableNextColumn();
		ImGui::TextColored(haveFolder ? kGreen : kAmber, "%s 1  Videos folders", haveFolder ? "[x]" : "[ ]");
		ImGui::Dummy(ImVec2(0, 6));
		folderRows();

		ImGui::TableNextColumn();
		ImGui::TextColored(haveIpad ? kGreen : kAmber, "%s 2  Connect the iPad", haveIpad ? "[x]" : "[ ]");
		ImGui::Dummy(ImVec2(0, 6));
		qrWidget(5.0f);
		urlRow();
		ipadStatusLine();
		toggle("URL token", "ipad_token");

		ImGui::TableNextColumn();
		ImGui::TextColored(haveExport ? kGreen : kDim, "%s 3  Output (optional)", haveExport ? "[x]" : "[ ]");
		ImGui::Dummy(ImVec2(0, 6));
		exportRows();
		ImGui::Dummy(ImVec2(0, 8));
		linkRows();
		ImGui::Dummy(ImVec2(0, 8));
		displayRows();
		ImGui::EndTable();
	}
	ImGui::Dummy(ImVec2(0, 24));
	ImGui::PushStyleColor(ImGuiCol_Button, haveIpad ? ImVec4(0.2f, 0.55f, 0.3f, 1) : ImVec4(0.3f, 0.3f, 0.33f, 1));
	if (ImGui::Button(haveIpad ? "Go live  >" : "Go live without an iPad  >", ImVec2(contentW, 56)))
		ctx.instrument->setSwitch("show_ui", false);
	ImGui::PopStyleColor();
	ImGui::TextColored(kDim, "U brings this screen back. The Program keeps running underneath.");
	ImGui::EndGroup();
	ImGui::End();
}

// ---------- the switcher ----------

int variant = -1;

void switcher() {
	if (variant < 0) {
		variant = 1;
		if (const char* env = std::getenv("VL_UI_VARIANT"))
			for (int i = 0; i < kCount; ++i)
				if (std::string(env) == kKeys[i]) variant = i;
	}
	int next = variant;
	ImGuiIO& io = ImGui::GetIO();
	if (!io.WantTextInput) {
		if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) next = (variant + kCount - 1) % kCount;
		if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) next = (variant + 1) % kCount;
	}
	ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y - 14), ImGuiCond_Always,
	                        ImVec2(0.5f, 1.0f));
	ImGui::SetNextWindowViewport(vp->ID);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.85f, 0.15f, 0.55f, 0.95f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18.0f);
	ImGui::Begin("##prototype-switcher", nullptr,
	             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
	                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
	if (ImGui::ArrowButton("##prev", ImGuiDir_Left)) next = (variant + kCount - 1) % kCount;
	ImGui::SameLine();
	ImGui::Text("PROTOTYPE  %s (%s)", kKeys[variant], kNames[variant]);
	ImGui::SameLine();
	if (ImGui::ArrowButton("##next", ImGuiDir_Right)) next = (variant + 1) % kCount;
	ImGui::End();
	ImGui::PopStyleVar();
	ImGui::PopStyleColor();
	if (next != variant) {
		if (variant == 2) uninstallMenus();
		variant = next;
	}
}

} // namespace

void prototypeNativeUi(const ParamBus& params, Instrument& instrument, const LinkBridge& link, const RingBuffer& ring,
                       float dt, const SourceController& source, const WebInterface& web, const FolderList& folders) {
	ctx = {&params, &instrument, &link, &web, &folders};
	switcher();
	switch (variant) {
	case 0: {
		ControlsPanel panel;
		panel.draw(params, instrument, link, ring, dt, source, web, folders);
		break;
	}
	case 1: variantA(dt); break;
	case 2: variantB(); break;
	case 3: variantC(); break;
	}
}
