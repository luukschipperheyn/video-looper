#import <Cocoa/Cocoa.h>

#include "ui/MacMenus.hpp"

#include "control/Instrument.hpp"
#include "io/FolderList.hpp"
#include "link/LinkBridge.hpp"
#include "remote/WebInterface.hpp"
#include "ui/ParamBus.hpp"
#include "util/MacFileDialog.hpp"

#include <cmath>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace {

// One menu item that runs through the shared target. An item without an action is an info line, shown greyed.
struct Item {
	std::function<void()> act;
	std::function<bool()> checked;      // empty: no check mark
	std::function<std::string()> title; // empty: the title stays as made
	std::function<std::string()> tip;   // empty: no tooltip
	std::function<bool()> enabled;      // empty: on whenever there is an action
};

// Preview in a Corner: Small, Medium, Large, as preview_scale.
constexpr float kPreviewSizes[] = {0.2f, 0.3f, 0.45f};
const char* const kPreviewSizeNames[] = {"Small", "Medium", "Large"};
constexpr int kQuanta[] = {1, 2, 4, 8, 16};

NSString* ns(const std::string& text) {
	return [NSString stringWithUTF8String:text.c_str()];
}

std::string lastPart(const std::string& path) {
	std::string name = std::filesystem::path(path).filename().string();
	return name.empty() ? path : name;
}

std::string counted(int n, const char* one, const char* many) {
	return std::to_string(n) + " " + (n == 1 ? one : many);
}

} // namespace

@interface VLMenuTarget : NSObject <NSMenuDelegate, NSMenuItemValidation> {
@public
	MacMenus::Menus* menus;
}
@end

struct MacMenus::Menus {
	const ParamBus& params;
	Instrument& instrument;
	const WebInterface& web;
	const LinkBridge& link;
	const FolderList& folders;
	std::vector<Item> items;
	std::vector<NSMenuItem*> tops;
	VLMenuTarget* target = nil;

	NSMenuItem* add(NSMenu* menu, const char* title, Item item, NSString* key = @"",
	                NSEventModifierFlags mods = NSEventModifierFlagCommand) {
		NSMenuItem* made = [[[NSMenuItem alloc] initWithTitle:ns(title) action:@selector(fire:)
												keyEquivalent:key] autorelease];
		made.keyEquivalentModifierMask = mods;
		made.target = target;
		made.tag = NSInteger(items.size());
		items.push_back(std::move(item));
		[menu addItem:made];
		return made;
	}

	void info(NSMenu* menu, std::function<std::string()> title, std::function<std::string()> tip = nullptr) {
		add(menu, "", {nullptr, nullptr, std::move(title), std::move(tip)});
	}

	Item flip(const char* name) {
		return {[this, name] { instrument.toggle(name); }, [this, name] { return params.getBool(name); }};
	}

	NSMenu* top(const char* title) {
		NSMenu* main = [NSApp mainMenu];
		if (!main) {
			main = [[[NSMenu alloc] initWithTitle:@""] autorelease];
			[NSApp setMainMenu:main];
		}
		NSMenu* menu = [[[NSMenu alloc] initWithTitle:ns(title)] autorelease];
		NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle:ns(title) action:nil keyEquivalent:@""] autorelease];
		item.submenu = menu;
		// Before the Window menu, as macOS apps order theirs.
		NSInteger at = main.numberOfItems;
		for (NSInteger i = 0; i < main.numberOfItems; ++i)
			if ([main itemAtIndex:i].submenu == [NSApp windowsMenu] && [NSApp windowsMenu]) at = i;
		[main insertItem:item atIndex:at];
		tops.push_back(item);
		return menu;
	}

	void looperMenu() {
		NSMenu* menu = top("Looper");
		info(menu, [this] {
			if (!web.enabled()) return std::string("⚠︎ Web interface could not start");
			int n = web.clientCount();
			if (n == 0) return std::string("○ Waiting for an iPad");
			return "● " + (n == 1 ? std::string("iPad") : counted(n, "iPad", "iPads")) + " connected";
		});
		add(menu, "Copy Web interface URL",
		    {[this] {
				 NSPasteboard* board = [NSPasteboard generalPasteboard];
				 [board clearContents];
				 [board setString:ns(web.url()) forType:NSPasteboardTypeString];
			 },
		     nullptr, nullptr, nullptr, [this] { return web.enabled(); }},
		    @"c", NSEventModifierFlagCommand | NSEventModifierFlagShift);
		add(menu, "Show Connect Card", flip("show_card"), @"k");
		add(menu, "Require URL Token", flip("ipad_token"));
		[menu addItem:[NSMenuItem separatorItem]];

		Instrument* inst = &instrument; // the dialogs answer after this call, on the main thread
		add(menu, "Add Videos Folder…", {[inst] {
				macOpenDirectoryDialogAsync("Add Videos Folder", [inst](std::string path) {
					if (!path.empty()) inst->addFolder(path, scanVideos(path));
				});
			}},
		    @"o");
		NSMenuItem* folderItem = [[[NSMenuItem alloc] initWithTitle:@"Videos Folder" action:nil
													  keyEquivalent:@""] autorelease];
		NSMenu* folderMenu = [[[NSMenu alloc] initWithTitle:@"Videos Folder"] autorelease];
		folderMenu.delegate = target;
		folderItem.submenu = folderMenu;
		[menu addItem:folderItem];
		add(menu, "Open Video…", {[inst] {
				macOpenFileDialogAsync("Open Video", [inst](std::string path) {
					if (!path.empty()) inst->loadVideo(path);
				});
			}},
		    @"o", NSEventModifierFlagCommand | NSEventModifierFlagShift);
		[menu addItem:[NSMenuItem separatorItem]];

		add(menu, "Export To…", {[inst] {
				macSaveFileDialogAsync("Export To", "looper.mov", [inst](std::string path) {
					if (!path.empty()) inst->setText("record_path", path);
				});
			}},
		    @"e", NSEventModifierFlagCommand | NSEventModifierFlagShift);
		info(
			menu,
			[this] {
				std::string path = params.getString("record_path");
				return path.empty() ? std::string("No Export file") : "Export file: " + lastPart(path);
			},
			[this] { return params.getString("record_path"); });
	}

	void linkMenu() {
		NSMenu* menu = top("Link");
		add(menu, "Ableton Link", flip("link_enabled"), @"l");
		info(menu, [this] {
			if (!link.isAvailable()) return std::string("Link is not built in");
			return counted(link.getNumPeers(), "peer", "peers");
		});
		add(menu, "Start/Stop Sync", flip("link_startstop"));
		[menu addItem:[NSMenuItem separatorItem]];
		for (int q : kQuanta)
			add(menu, ("Quantum " + std::to_string(q)).c_str(),
			    {[this, q] { instrument.setNumber("quantum", q); },
			     [this, q] { return std::lround(params.getFloat("quantum")) == q; }});
	}

	void displayMenu() {
		NSMenu* menu = top("Display");
		add(menu, "Preview in a Corner", flip("show_preview"), @"p");
		for (int i = 0; i < 3; ++i) {
			float scale = kPreviewSizes[i];
			add(menu, (std::string("Preview Size ") + kPreviewSizeNames[i]).c_str(),
			    {[this, scale] { instrument.setNumber("preview_scale", scale); },
			     [this, scale] { return std::fabs(params.getFloat("preview_scale") - scale) < 0.005f; }});
		}
		[menu addItem:[NSMenuItem separatorItem]];
		add(menu, "Preview in Its Own Window", flip("preview_window"));
		add(menu, "Playheads", flip("show_playheads"));
	}
};

@implementation VLMenuTarget
- (void)fire:(NSMenuItem*)sender {
	NSInteger tag = sender.tag;
	if (tag < 0 || tag >= NSInteger(menus->items.size())) return;
	if (menus->items[tag].act) menus->items[tag].act();
}

- (void)chooseFolder:(NSMenuItem*)sender {
	menus->instrument.chooseFolder([(NSString*)sender.representedObject UTF8String]);
}

- (BOOL)validateMenuItem:(NSMenuItem*)item {
	if (item.action == @selector(chooseFolder:)) {
		bool current = menus->params.getString("videos_folder") == [(NSString*)item.representedObject UTF8String];
		item.state = current ? NSControlStateValueOn : NSControlStateValueOff;
		return YES;
	}
	NSInteger tag = item.tag;
	if (item.action != @selector(fire:) || tag < 0 || tag >= NSInteger(menus->items.size())) return YES;
	const Item& entry = menus->items[tag];
	if (entry.checked) item.state = entry.checked() ? NSControlStateValueOn : NSControlStateValueOff;
	if (entry.title) item.title = ns(entry.title());
	if (entry.tip) item.toolTip = ns(entry.tip());
	return entry.act != nullptr && (!entry.enabled || entry.enabled());
}

// The Videos Folder submenu: the Folder list, the current one checked.
- (void)menuNeedsUpdate:(NSMenu*)menu {
	[menu removeAllItems];
	for (const std::string& path : menus->folders.paths()) {
		NSMenuItem* item = [[[NSMenuItem alloc] initWithTitle:ns(lastPart(path))
													   action:@selector(chooseFolder:)
												keyEquivalent:@""] autorelease];
		item.target = self;
		item.representedObject = ns(path);
		item.toolTip = ns(path);
		[menu addItem:item];
	}
	if (menus->folders.paths().empty()) [menu addItemWithTitle:@"No Videos folder yet" action:nil keyEquivalent:@""];
}
@end

MacMenus::MacMenus(const ParamBus& params, Instrument& instrument, const WebInterface& web, const LinkBridge& link,
                   const FolderList& folders)
	: menus(new Menus{params, instrument, web, link, folders}) {
	menus->target = [VLMenuTarget new];
	menus->target->menus = menus.get();
	menus->looperMenu();
	menus->linkMenu();
	menus->displayMenu();
}

MacMenus::~MacMenus() {
	NSMenu* main = [NSApp mainMenu];
	for (NSMenuItem* item : menus->tops)
		if ([main indexOfItem:item] >= 0) [main removeItem:item];
	[menus->target release];
}
