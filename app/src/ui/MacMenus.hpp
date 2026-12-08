#pragma once

#include <memory>

class FolderList;
class Instrument;
class LinkBridge;
class ParamBus;
class WebInterface;

// The Looper, Link, and Display menus in the macOS menu bar: what the Mac does that the Web interface cannot.
// Every item that changes the instrument asks the Instrument. Items run on the main thread while GLFW polls
// events. Everything passed in must outlive the menus. Create it after the main window.
class MacMenus {
public:
	MacMenus(const ParamBus& params, Instrument& instrument, const WebInterface& web, const LinkBridge& link,
	         const FolderList& folders);
	~MacMenus();
	MacMenus(const MacMenus&) = delete;
	MacMenus& operator=(const MacMenus&) = delete;

	struct Menus;

private:
	std::unique_ptr<Menus> menus;
};
