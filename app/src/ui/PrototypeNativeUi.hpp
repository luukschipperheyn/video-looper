#pragma once

// PROTOTYPE — throwaway, not for main.
// Question: once the Web interface is the main UI, what should the Mac keep, and how should it show it?
// Four variants in the running app, switched with the bar at the bottom (or ← / →):
//   0 Current     the Controls window as it is today, for comparison
//   A Setup panel one compact window with only the Mac-only things
//   B Menu bar    no window: macOS menus for the Mac-only things, a connect card on the Program until an iPad joins
//   C Pre-show    a setup screen before the set ("Go live" hides it), then a clean Program with one status dot
// Start on a variant with VL_UI_VARIANT=0|A|B|C. The Web interface is always on in every variant.

class FolderList;
class Instrument;
class LinkBridge;
class ParamBus;
class RingBuffer;
class SourceController;
class WebInterface;

void prototypeNativeUi(const ParamBus& params, Instrument& instrument, const LinkBridge& link, const RingBuffer& ring,
                       float dt, const SourceController& source, const WebInterface& web, const FolderList& folders);
