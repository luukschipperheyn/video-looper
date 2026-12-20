# Video Looper — as-is context

macOS OpenGL/ImGui app that loops live/file/webcam/shader video into a dual-bank GPU frame ring, overdubs with blend modes + ADSR, optional post FX, Ableton Link tempo, and disk export to `.mov`. **No audio path.** This document describes behavior as implemented in source (static read); it is not a product roadmap.

Entry: `app/src/main.cpp` → `App::run()` in `app/src/App.cpp`.

---

## Usage context

Target use is **live VJ performance**: steady frame rate and no hitches or lost loops mid-set outweigh offline quality. No formal memory or resolution budget is set yet.

GPU memory is dominated by the ring: `2 banks × 120 frames × 1280 × 720 × 4 bytes` (~0.88 GB). The Loop is 1280×720 for the set (ADR-0002), so a Retina or 4K window does not multiply this. Any feature that adds per-frame GPU storage multiplies against this.

Test clips for the File source and folder/commit paths: `~/Movies/video-datasets/vids` (~100 `.mp4`, mixed sizes up to ~100 MB; `.json` manifests in the folder are skipped by the scan). No `.mkv`/`.avi` samples, so those extensions are untested.

---

## Platforms / deps / build

| Item | As implemented |
|------|----------------|
| OS | macOS only (`.mm` AVFoundation/AppKit, OpenGL.framework, `MACOSX_BUNDLE`) |
| Min OS | 11.0 (`app/macos/Info.plist`) |
| GL | OpenGL 4.1 core, forward-compat (`App.cpp` window hints) |
| Window | GLFW 3.4 (FetchContent), vsync on, default 1280×720 @ 60 refresh hint |
| UI | macOS menus (AppKit). Dear ImGui `docking` branch + glfw/opengl3 backends draws the connect card and the playheads; viewports off |
| Video I/O | AVFoundation / CoreMedia (`AVFFileSource`, `AVFWebcamSource`, `AVFRecorder`) — not FFmpeg |
| Shaders | `SHADER_DIR` compile def → `${CMAKE_SOURCE_DIR}/app/shaders` |
| Link | Optional `USE_ABLETON_LINK`; default OFF in CMake, ON in `build.sh` via sibling `../link` |
| C++ | C++20 |

Build/run commands: see `README.md`. Bundle camera privacy: `NSCameraUsageDescription` + Continuity Camera flag in `Info.plist`.

---

## Module map

| Path | Role |
|------|------|
| `app/src/App.cpp` | GLFW/ImGui lifecycle and main loop orchestration. One call a frame asks Export to take the frame that is due |
| `app/src/util/TrackingFrames.*` | Runs the frame from a timer while AppKit tracks a menu or a window resize or move, when the main loop is stopped |
| `app/src/control/ControlTable.hpp` | Every control once: name, type, default, range, whether the Web interface sees or sets it, whether it is saved, whether it is in a Video preset |
| `app/src/control/Instrument.*` | Carries out what a performer asks for from any surface: set a control (clamped), Panic, Prev/Next/random Video, load, Dub, choose a folder or the webcam, Save preset, Forget. It records `SourceStatus` into the controls. `SourcePort` is what it asks of the Source |
| `app/src/control/ConnectCard.*` | One frame of the connect card rule: the first time the Web interface has a client after launch, it asks the Instrument to turn `show_card` off, once. Tested in `app/tests/connect_card_test.cpp` |
| `app/src/control/Hotkeys.*` | One frame of the keys that are down, and whether a text field has focus. A rising key asks the Instrument for a change. Returns the Overdub hold and the Cue hold |
| `app/src/ui/ParamBus.*` | The current value of every control; a fresh bus holds the table's defaults |
| `app/src/looper/OverdubGate.*` | Decides per frame whether the Loop is written, with which image, blend mode and opacity: holds, ADSR, release tail, Erase, Cue, Commit bypass. Pure |
| `app/src/buffer/RingBuffer.*` | Dual-bank GPU textures/FBOs (`frameCount` frames × 2 banks); front = read, back = write |
| `app/src/looper/LoopPlan.*` | Pure frame of the Loop: read head, which back-bank slots are filled (Overdub, copy forward, or Bake FX), and when the banks swap |
| `app/src/looper/LooperEngine.*` | Runs that plan against the banks, then the playhead overlay. The picture path draws each slot |
| `app/src/gl/Compositor.*`, `Frame.cpp`, `PictureChoice.*` | The picture path. Keeps the framed Source, the Audition, and the Program as named images. Owns the blit and blend shaders, the quad, the frame size, those images, the picture texture (`PicturePort`), the Draw texture, and the export readback (`PictureRead`). `choosePictures` names the image the window, the preview, and Export ask for, and the opacity of the Audition: the record opacity while idle, the write opacity while cueing or overdubbing. Tested in `app/tests/picture_choice_test.cpp`. `initFrame` sets that size to 1280×720 at startup. The window does not call `resizeFrame`. `reloadShaders` polls the watches once. `drawSource` returns the Source FX stamp |
| `app/src/io/SourceController.*` | The life of the Source. Requests come from the Instrument. It opens a Video or webcam off the main thread, swaps it in with its first frame, and **Commit**s a Video until it ends. It writes no controls. No GL or AVFoundation; decoders come from a `DecoderFactory` and pictures go to a `PicturePort`. Tested with fake decoders in `app/tests/source_controller_test.cpp` |
| `app/src/io/FolderList.*` | The Folder list. Videos folders in order, one of them current, each with the Videos captured when it was added. Selecting one does not read the disk |
| `app/src/io/PageCache.*` | Opens the Videos on the Web interface's current page ahead of a tap, each at its own loop range |
| `app/src/io/AVFFileSource.*` / `AVFWebcamSource.*` | The AVFoundation `VideoDecoder` / `CameraDecoder`: file decode / camera → GL texture. `AVFDecoders.hpp` is their factory |
| `app/src/io/Export.*` | The life of Export: on, off, a failed start, and which frames are written. Turning it off, including a failed start and a size change, goes through the Instrument. When a frame is due it asks the picture path for the image by the name `choosePictures` returned. A writer that is not ready drops that frame and returns. Tested in `app/tests/export_test.cpp` |
| `app/src/io/AVFRecorder.*` | The AVFoundation `Recorder`: BGRA frames → `.mov`. The file format is H.264 in a QuickTime movie. The test fake implements the same port |
| `app/src/io/VideoSource.hpp` | `SourceKind { Shader, File, Black, Webcam, Draw }`; the ports `VideoDecoder`, `CameraDecoder`, `DecoderFactory`, and `PicturePort` |
| `app/src/io/DrawImage.mm` | Draw PNG → straight-alpha BGRA, bottom row first |
| `app/src/gl/FxPipeline.*` | Feedback / Diff / Chroma / Kaleido / Blur / Repeat / Grid; one pipeline on the Program, one on the Source; ping-pong targets; each owns its quad. The Source FX stamp is the placement the picture path used for the framed Source |
| `app/src/gl/Shader.*`, `FullscreenQuad.*`, `util/GlUtils.hpp` | GL helpers |
| `app/src/remote/WebInterface.*` | The Web interface. Once a frame, App gives it the Instrument and this frame's live state. It carries out the messages, Panic, the snapshot and the catalog, rejects, a load failure that stays until the Source recovers, the thumbnails, and the usage log, and gives back the pad holds |
| `app/src/remote/RemoteSession.*` | The HTTP and WebSocket adapter under that call: the page, the token, framing, the pad holds, and the silence window (300 ms). `MemoryWire` is the same adapter in memory, for tests |
| `app/src/remote/RemoteApply.*` | The snapshot and reject text the Web interface sends |
| `app/web/page_state.js` | Control state for the Web interface. Finger, value, frame, reject, and link loss. Tested in `app/tests/page_state_test.js` |
| `app/src/setup/SetupStore.*` | Performance setup (the controls the table marks Saved, plus the Folder list) saved when a control settles and restored at launch |
| `app/src/setup/VideoPresets.*` | Video presets: the preset controls per Video, keyed by filename and size, in `video-presets.json`. Saved on Save preset, removed on Forget |
| `app/src/ui/MacMenus.*` | The Looper, Link, and Display menus in the macOS menu bar. Every change goes through the Instrument |
| `app/src/ui/ConnectCardView.*` | Draws the connect card with ImGui |
| `app/src/clock/Clock.hpp` | Local beat accumulator from BPM × dt |
| `app/src/link/LinkBridge.*` | Real Ableton Link when `USE_ABLETON_LINK`; else local stub |
| `app/src/util/HotReload.*` | mtime watches for shader reload |
| `app/src/util/MacFileDialog.*` | Native open/save/directory dialogs |
| `app/shaders/*` | Vert/frag used by blit, blend, test pattern, FX |

---

## Main-loop stages

Order inside `App::run`’s `while`, each frame. The frame keeps running while a menu is open or the window is being resized: `TrackingFrames` runs it from a timer about 60 times a second.

1. **Poll** GLFW events  
2. **Hotkeys** (see UI + hotkeys). They run from the keys that are down. ImGui `WantCaptureKeyboard` means a text field has focus, and then no hotkey fires and Space and C do not open the Overdub gate or Cue  
3. **Preview window** create/destroy from `preview_window`  
4. **Window** — read the framebuffer size for the viewport. The Loop stays 1280×720; a resize does not rebuild it or stop Export  
5. **Hot-reload** — `reloadShaders` polls the watches once. Every program that uses a changed shader reloads, including both FX pipelines  
6. **`source.tick`, then `Instrument::record`** — a swap lands in the controls. The tick uploads a webcam or Video frame into the Compositor's picture texture; the `Compositor` then draws Shader, Black, or the placed picture as the framed Source  
7. **Clock / Link** — tempo → `readFps` (optionally coupled to BPM)  
8. **Web interface, connect card, then the Overdub gate** — the first `WebInterface::frame` opens the server. `WebInterface::frame` takes the Instrument and this frame's live state and gives back the pad holds. The live state carries the previous frame's loop fraction, envelope, and gate flags, the Folder list, a new load failure, the Export failure, and thumbnails that just finished. `ConnectCard::frame` takes the client count. `OverdubGate::step` takes those holds and returns this frame's write: overdub or not, opacity, image, blend mode, Cue  
9. **`looper.step`** — one call advances the read head, plans every back-bank fill and any swap, then does the texture work. Cue is decided here: the plan writes nothing and does not swap. The picture's textures are the front bank from before a swap  
10. **Pictures** — `choosePictures` names the window, the preview, and Export. The picture path keeps the Program (Program FX when it is on, otherwise the Loop) and the Audition. While idle the Audition is at the record opacity, so the preview shows the Source over the Loop. While cueing or overdubbing, including Bake FX, the Audition is at the write opacity  
11. **Present** — the window asks for the Audition while cueing or overdubbing, including Bake FX, and for the Program otherwise, scaled to fit  
12. **Export** — `Export::frame` sees the control. A rising edge starts the writer. A falling edge stops it. A failed start asks the Instrument to turn Export off and keeps a reason. While it is on, a due frame asks the picture path for the named image (BGRA, top row first) and appends it at `record_fps`. A writer that is not ready drops that frame and returns  
13. **Inset and second window** — each asks for the Audition, scaled to fit  
14. **ImGui** connect card (`show_card`) + optional playhead overlay  
15. **Swap** buffers

Ring size is fixed at **120** frames at **1280×720** (`initFrame(kLoopWidth, kLoopHeight, ...)`, constants in `LoopFrame.hpp`). The window only scales that image.

---

## Sources

`SourceKind` (`VideoSource.hpp`):

| Kind | Preview content |
|------|-----------------|
| Shader (0) | `test_pattern.frag` into preview FBO (`uTime`, `uResolution`) |
| File (1) | `AVFFileSource` — loop, pause, normalized loop start/length, Free vs Trigger run mode |
| Black (2) | Clear preview FBO to black |
| Webcam (3) | `AVFWebcamSource` by `webcam_index` |
| Draw (4) | The picture from the Web interface canvas, stretched over the loop frame |

File and webcam frames are drawn into the Source, then that image is what an Overdub writes. **Preserve aspect** (`video_aspect`, default on) fits them with contain: the image fills the loop's width or its height. Off stretches them to the loop frame first. **Black bars** (`video_bars`, default on) paints the unused side black; off leaves it transparent, so the Loop shows through and an Overdub does not paint it. The Web interface Source trackpad drags with one finger, a mouse button, or a trackpad click to translate. A pinch moves by the midpoint and scales and rotates (`video_tx`, `video_ty`, `video_sx`, `video_sy`, `video_rot`, identity at 0, 0, 1, 1, 0). With Preserve aspect on, a pinch scales both axes together. A trackpad pinch does the same. Safari reports the center, the scale, and clockwise rotation, so the center moves the Source. Chromium and Firefox report that pinch as a wheel event with the ctrl key set, which carries the scale. A wheel without the ctrl key does not scale or rotate. The page itself stays at scale 1: a pinch anywhere and a double tap do not zoom the page. Alt-drag scales: dragging up by the frame height doubles it, and with Preserve aspect off a sideways drag scales width the same way. Shift-drag or the right button rotates: a drag across the frame width is half a turn, and dragging right turns the image clockwise. Shader, Black, and Draw ignore the transform and fill the loop frame. The switches are on the Web interface Source section.

**Videos folder**:

- The Folder list holds every Videos folder and the Videos captured when that folder was added. Add Videos Folder… in the Looper menu and setting `videos_folder` each scan the folder once for `.mp4`, `.mov`, `.m4v`, `.mkv`, and `.avi`, add it, and make it current. Choosing a folder already on the list uses those stored Videos. The frame loop publishes their filenames. A load, a Dub, and a primed page take paths from that list.
- `V` picks a Video from the current Videos folder and loads it as the Source, the same way Prev and Next do. It does not Commit.
- Prev and Next step through the Videos on the current Videos folder and load immediately.

**Web interface** (`app/web/index.html`): The app serves this one page. The socket adapter inlines `app/web/gestures.js` at `/*GESTURES*/` and `app/web/page_state.js` at `/*PAGE_STATE*/`, and replaces `/*CONTROL_SCHEMA*/` with the control schema. ADR-0001 keeps the page as one file the server sends, with those scripts inlined. The protocol stays independent of the client.

App calls `WebInterface::frame` once a frame, before the Overdub gate. That call carries out every message. Panic, in that one place, releases the Latch, the latched Cue, and every held pad. The same call sends the snapshot. A later frame sends the Videos and the Folder list again only after they change, and it skips a snapshot that matches the last one. A load failure stays on the snapshot until that load swaps in, or until the Source is Shader, Black, or Draw. A Draw picture comes back from the call and is stretched on the following frame.

`page_state.js` holds the control values. The page reports finger down, the value, finger up, a frame, a reject, and link loss, then paints the module's state. `create` takes the socket and the timers. A finger locks the controls it is on, so a snapshot keeps the value under the finger until the finger lifts. The Overdub blend grid, the FX blend picker, and the Source FX blend picker use that lock. A hold on the Overdub gate, Erase, or Cue sends `hold` at once and again every 100 ms until the finger lifts, the link drops, or Panic runs. Panic sends `panic` and stops those holds. The use log records one `release` per hold that was down, and one `act` for Panic.

**Web interface grid** (`app/web/index.html`): The folder chips are the Folder list. The chip whose path equals `videos_folder` is the current one. The grid is the filenames of that folder's Videos. Select loads the tapped Video as the Source. Dub does that and Commits it, so the Video is written into the Loop at full opacity from its start to its end and stays the Source. The page sends the filenames on screen; `PageCache` opens those Videos on a background thread, each at its own loop range, so a tap swaps a ready one in. A Video that is not ready yet still loads, and a Dub Commits when that load swaps in. An amber dot in the corner of a grid cell marks a Video with a Video preset. The Video loop section has **Save preset** and **Forget**. Both work only while the Source is a Video. Forget also needs a preset. An amber dot beside the section title shows that a preset control differs from the current Video's preset.

**Draw** replaces that grid with a canvas. Pen, eraser, six colors, two brush sizes, and clear. The ground is transparent or black. Strokes stay in the page when the Source changes away and back, until the page reloads; they are not in the setup file. While Draw is the Source the page sends the picture as a PNG on a binary WebSocket frame, throttled while the finger moves and once when it lifts. A newer picture replaces one still waiting. The app stretches it over the loop frame. Transparent pixels do not paint the Loop; a black ground does. An empty Draw, before the first picture, is transparent.

**File Trigger mode** (`file_run_mode == 1`): on rising edge of the Source overdub gate or Cue, `Instrument::restartVideo` restarts the Video when the Source is a Video. Erase does not restart it.

---

## Looper / ring

The Loop is one step per frame (`LooperEngine::step`). `planLoop` is the pure part: it advances the read head, says which slot is on screen, and lists the back-bank fills and the swaps. The engine then blits or blends those slots. App does not hand the read indices back in.

**RingBuffer** — two banks of `N` RGBA8 textures+FBOs. Reads use the **front** bank. Writes bind the **back** bank. `swapBanks()` flips them when the plan says the pass is complete.

**Read.** The head moves by `readFps * dt`. The picture is the slot the head was on at the start of the step (`idx0`), mixed toward the next slot (`idx1`). Those textures are taken from the front bank before any swap in the same step.

**Write.** Each back-bank slot is filled once per pass:

- **Bake FX** replaces the slot with the Program FX picture  
- **Overdub** blends the Source over the front slot (Erase blends black; a Commit is an Overdub at full opacity)  
- otherwise the slot is **copied forward** from the front bank, so the next pass keeps the Loop  

On the frame the head crosses the loop point, the plan fills every slot of that pass that is not filled yet, including the slots past the one on screen, then swaps. A frame that jumps more than one pass fills each of those passes once and swaps once per pass. The slots the head has already entered in the new pass are filled on later frames.

**Cue** (`C` held, latched Cue, or the Cue pad): the head still advances, and the plan fills nothing and does not swap, so the Loop on screen is unchanged. A loop point crossed during Cue is owed. When Cue ends, the unfilled slots of that pass are copied forward and the owed swap happens. The banks are a complete Loop again.

**Record gate**: Latch (`arm_record`) **or** Space held **or** the Overdub pad **or** Erase. With the envelope on, `shouldRecordOnRelease` latches so release still writes while the envelope is above 0. Cue clears that latch while active.

**Erase** (Web interface hold under Overdub): opens that same gate, so the ADSR runs as an Overdub, and the image is opaque black rather than the Source. The blend mode is bypassed: the write is Mix, so the envelope fades the Loop toward black. Opacity still scales it. Source FX is not applied to the black. While Erase is held it wins over Latch, Space, and the Overdub pad. Releasing it while one of those still holds the gate switches the image back to the Source immediately. Releasing it with the gate closed keeps writing black through the release tail. Cue still skips the ring write. Commit still writes the Video.

**ADSR** (`env_*`, default on): phases 0 idle → 1 attack → 2 decay → 3 sustain → 4 release. Disabled or a Commit in progress → opacity is binary (gate/commit) rather than enveloped. The write opacity is `record_blend_opacity` × envelope or gate. All of this section lives in `OverdubGate` and is tested frame by frame in `app/tests/overdub_gate_test.cpp`.

**Blend modes** (0–11): Mix, Add, Multiply, Screen, Overlay, Difference, Lighten, Darken, Hard Light, Soft Light, Color Dodge, Color Burn — shader `texture_blend_two.frag` via `uMode`.

**Playheads**: ImGui foreground bar — cyan read, red write index (`show_playheads`).

---

## FX

Two chains, each an `FxPipeline`. **Program FX** (`fx_enabled`) is drawn into the Program image each frame. The window shows that image when it is not cueing or overdubbing. **Source FX** (`source_fx_enabled`) runs on the framed Source; Cue, the Audition, an Overdub, and the inset preview all use that image. Source FX Repeat and Grid are the exception: they stamp the whole Video or webcam picture at its placement, so a picture that runs past the frame is not cropped before it is repeated. The frame still clips whatever falls outside it. Source FX does not change the Loop until an Overdub writes it. Each chain keeps its own previous frame, so feedback on one does not leak into the other. Source FX adds two full-frame targets, not ring frames.

| Mode | Name | Notes |
|------|------|--------|
| 0 | Feedback | Program FX default |
| 1 | Difference | |
| 2 | Chromatic | |
| 3 | Kaleido | |
| 4 | Blur | separable X then Y, after the feedback pass |
| 5 | Repeat | extra copies along one step. Distance is `param1` as a fraction of the frame height. Angle is `param2` in turns (0 points right, increasing turns upward). Count is `fx_count` or `source_fx_count`, 0..16 extra copies. Copies combine with `fx_repeat_blend` or `source_fx_repeat_blend` (the Overdub blend modes, default Lighten). Black does not cover; a copy landing on empty black is placed as itself. Samples outside the frame are black. |
| 6 | Grid | the same stamp on that step and on the perpendicular step (`turns + 0.25`). Count is extra copies along each axis, 0..6, so a count of 4 is a 5×5 grid. Same distance, blend, and black-does-not-cover rule as Repeat. |

Program params: `fx_param1/2/3`. Source params: `source_fx_param1/2/3`. Source FX defaults to Repeat, distance 0.12, angle 0, count 4. `fx_commit` + Program `fx_enabled` writes the previous Program FX output into the ring instead of the live Source. Shaders hot-reload via `HotReload` watches under `app/shaders/`. `reloadShaders` polls those watches once and reloads the picture-path programs and both FX pipelines from that result. The Source pipeline reloads from the Program pipeline's result. A vertex-shader edit reaches every program that uses it. Repeat and Grid on Source FX stamp the placement `drawSource` returned for that frame.

---

## Clock / Link

- Local `Clock`: `beats += (bpm/60)*dt`, phase = `fmod(beats, quantum)`.  
- `tempo_coupled` (default **true** in ParamBus init): `readFps = 60 * (bpm/120) * read_speed_mult`.  
- Else: `readFps = 60 * read_speed_mult`.  
- With Link enabled: tempo (and start/stop/playing flags) come from `LinkBridge`; BPM written back into ParamBus.  
- Without `USE_ABLETON_LINK`: stub advances local beats; `getNumPeers()==0`; start/stop sync is no-op; `isAvailable()==false`.

---

## Export

Separate from an Overdub, which writes into the Loop. `Export` owns on, off, a failed start, and the frame cadence. The Web interface turns it on and off through the Instrument. Export To… in the Looper menu sets the path. The Instrument refuses Export with no path (`no export path`). `Export` does not check the path again.

- A rising edge starts the `Recorder` at the Loop's resolution (1280×720) and at `record_fps`. `AVFRecorder` writes H.264 in a QuickTime `.mov`, the same format as before
- A failed start asks the Instrument to turn Export off. The reason `could not start` stays on `Export::failure` and the snapshot field `export_error`. The Web interface shows that reason beside Export, the same way it shows a Source load failure from `source_error`
- Turning Export off goes through the Instrument. The falling edge stops the writer. A window resize does not stop Export
- When a frame is due, Export asks the picture path for the image named by `choosePictures` (the Program, with Program FX when it is on), not the Audition
- A 24 fps export against a 60 Hz frame loop writes 24 frames in one second. A writer that is not ready drops that frame and returns, so the frame loop is not stalled

---

## UI + hotkeys

The Web interface is where the instrument is played. The Mac has only what a browser on the iPad cannot do (ADR-0004), in three macOS menus (`MacMenus.mm`). Every item that changes the instrument asks the Instrument. Info items are greyed and show the current state when the menu opens.

- **Looper**: iPad status, Copy Web interface URL ⇧⌘C, Show Connect Card ⌘K, Require URL Token, Add Videos Folder… ⌘O, Videos Folder (the Folder list, the current one checked), Open Video… ⇧⌘O, Export To… ⇧⌘E, and the Export file.
- **Link**: Ableton Link ⌘L, the peer count, Start/Stop Sync, Quantum 1 / 2 / 4 / 8 / 16.
- **Display**: Preview in a Corner ⌘P, Preview Size Small / Medium / Large (`preview_scale` 0.2 / 0.3 / 0.45), Preview in Its Own Window, Playheads.

The iPad status in the Looper menu says "Web interface could not start" when the server is not listening.

**Web interface server**: always on. The first frame opens it. A failed start is not tried again.

**Connect card** (`show_card`, starts on): sits in the middle of the Program. It shows the Web interface QR code, its URL, and "Scan with the iPad to play". When the server did not start, it shows "Web interface could not start" instead. The first time a client connects after launch, the app turns the card off, once. A disconnect does not bring it back. U and ⌘K show or hide it. Nothing else is drawn on the Program except the playheads.

### Hotkeys

| Key | Action |
|-----|--------|
| `U` | Show or hide the connect card (`show_card`) |
| `1`–`9`, `0` | `record_blend_opacity` = 0.1…0.9, 1.0 |
| `-` / `=` | Equal cycles Shader, File, Black, Webcam and stops there. Draw stays out of that cycle. Minus steps back through that cycle, and while Draw is the Source it returns to Black. Both stops are `Instrument::stepSourceKind`. |
| `[` / `]` | Prev/next `record_blend_mode` (0–11) |
| `'` / `\` | Prev/next `fx_mode` (0–6) |
| `V` | random Video. It does not Commit. |
| Space | Hold opens the Overdub gate |
| `C` | Hold opens Cue |

---

## Controls

`app/src/control/ControlTable.hpp` lists every control once: name, type, default, range, whether the Web interface sees it (`Web::Hidden` / `Read` / `Write`), whether it is in the saved setup (`Keep::Session` / `Saved` / `StartsOff`), and whether it is in a Video preset (`Preset::In` / `Out`). A fresh `ParamBus` holds those defaults, so getters take no fallback. The schema the page reads, the snapshot, and the saved setup's fields all come from the table. To add a control, add its row. The snapshot also carries `loop_w` and `loop_h`, the Loop's resolution, and the page takes its aspect from those.

A change from the Mac menus, a hotkey, or the Web interface goes through `Instrument`, which clamps numbers to the table's range and does what follows from the change: Preserve aspect copies scale x onto scale y, choosing Shader, Black, or Draw asks the Source to show that, choosing a Video loads `file_path` when one is set, editing `file_path` loads that Video, every Video load asks for that Video's own loop range, choosing the webcam or its index starts a webcam load, loop and pause and the loop range are sent as playback, a new tempo goes to Link when Link is on, Export with no path is refused. When a load swaps in, `Instrument::record` writes the Source kind, the Video path, and the webcam index, and a Video sets its preset controls (see Video presets). The Web interface adds the read-only check. Commit state is not a control; `SourceController::committing()` reports it.

## Saved setup

`~/Library/Application Support/video-looper/setup.json` is written 0.2 s after the setup stops changing, and again on quit. Launch applies it after the defaults, so a missing or broken file leaves the defaults. Launch restore of a Video, webcam, Shader, Black, or Draw is `Instrument::restoreSource`. Restored fields: blend, opacity, blend gain, envelope, FX, Source FX, Source kind and transform, black bars, preserve aspect, webcam, video loop / pause / run mode / loop range, current Video, Folder list, tempo, export path and export fps. A Commit plays its Video once and does not change video loop or pause. Latch, latched Cue, and Export start off (`Keep::StartsOff` in the control table). Link, the preview window, playheads, the connect card, the URL token, and the window are not in the file. A key the table does not list, such as an old `ipad_page`, is ignored. A folder that cannot be read is dropped. If the current Video cannot be opened, the Source stays a Video, nothing is loaded, and the Web interface keeps the load failure on its snapshot. The Loop's frames are not restored (ADR-0003). A restored Video's first frame is the start of its saved loop range. Video presets are in `video-presets.json`, not in this file. At launch this file's values win over the current Video's preset.

`web-use.jsonl` in that same folder is an append-only record of Web interface gestures, one JSON object per line: `at` (UTC), `e` (`set`, `hold`, `release`, `open`, `close`, `chain`, `tap`, `act`), `name`, and `v` when the gesture has a value. A fader, blend swipe, transform, or envelope drag is one `set` when the finger lifts, with the value it landed on. A trackpad pinch is one `set` when the gesture ends. A held Overdub gate, Erase, or Cue is one `hold` and one `release`, not the repeats that keep the pad down. Opening the ADSR/opacity layer or Setup is `open` / `close`. The file keeps its newest lines once it passes 4 MB. It is not restored into the instrument and it is not sent off the Mac.

## Video presets

A Video preset is the controls the table marks `Preset::In`, saved for one Video:

- **In:** the loop range, loop, pause, Free/Trigger, the framing (translate, scale, rotate, Preserve aspect, Black bars), Source FX, blend gain, the Overdub blend mode, opacity, and ADSR, Program FX, and Bake FX.
- **Out:** tempo, read speed, the Source kind, the webcam, Export, and the Folder list.

`~/Library/Application Support/video-looper/video-presets.json` holds them, keyed by the Video's filename and its size in bytes. The same file in two folders shares a preset, and a copied folder keeps its presets. Save preset and Forget write the file at once. A missing file, or one that is not JSON, means no presets; the first write moves a broken file aside to `video-presets.json.broken`. A bad entry or control in the file is skipped. A Video's size is read again on Save preset, Forget, a swap in, and choosing a folder. Nothing is saved automatically.

- The current Video is the one the Source plays now, not a requested one that has not swapped in.
- **Save preset** stores the current preset controls for the current Video. **Forget** removes its preset and leaves the controls. Forget on a Video without a preset does nothing. Both are refused (`not a video`) unless the Source is a Video with a path, and refused (`could not save`) when the file cannot be written. After either, the page is primed again at the new ranges, without the current Video.
- Every Video load (Select, Dub, a primed page, Prev, Next, random, the `file_path` field) asks the Source for that Video's own loop range: from its preset, else the table defaults. A Video opened ahead of a tap opens at that range, a Dub Commits that part, and Trigger restarts at its start. The Source plays a Video that swaps in at the range it was loaded at.
- When the Video swaps in, `Instrument::record` sets every preset control from its preset. A Video without a preset gets the table defaults. Values outside a control's range are clamped. Then the Instrument sends playback. The controls do not change while the previous Video is still the Source. During a held Overdub or the Latch, the blend, opacity, and ADSR follow the new Video.
- The launch restore opens the current Video at the saved setup's range, and its swap keeps the saved setup's values.
- The snapshot carries `preset_saved` (the current Video has a preset) and `preset_dirty` (a preset control differs from that preset, or from its default without one). The catalog carries `presets`, the filenames in the current Videos folder that have one.

---

## Stubs / conditionals

By design:

| Observation | Where |
|-------------|--------|
| Ableton Link optional; stub without SDK | `LinkBridge.*`, CMake `USE_ABLETON_LINK` |
| No audio capture/playback/sync | no audio sources under `app/` |
| `RingBuffer::commitWrite` no-op | bank flip only on wrap |
| macOS / OpenGL only | CMake Apple frameworks |

---

## Known bugs

Confirmed unintentional by the owner. Fix rather than preserve.

| Bug | Where |
|-----|-------|
| Placeholder bundle id `com.example.video-looper` | `Info.plist` |

---

## Invariants & edge cases

1. **Bank coherence** — every back-bank slot is filled once per pass before the banks swap, including slots the wrap frame passes and slots Cue skipped. Copy keeps the Loop; Overdub and Bake FX replace it.  
2. **Cue never mutates the Loop** — the plan writes nothing and does not swap while Cue is on.  
3. **Commit** forces recording-active writes at opacity 1 and bypasses ADSR. The Video plays once for that Commit, and `file_loop` and `file_paused` stay the performer's. It ends when the reader is exhausted. A tick that holds the current frame does not end it.  
4. **Loop resolution** — 1280×720, set at startup and unchanged for the set (ADR-0002). Resizing, moving, or fullscreening the window scales the Program, the inset, and the second window to fit. It does not rebuild the ring or stop Export.  
5. **Read interpolation** — present mixes `idx0`/`idx1` with `gain_mix`; write path uses integer slot indices.  
6. **FX present vs commit** — Program FX is kept in the Program image each frame. The window shows the Program when not cueing or overdubbing. Bake FX writes the previous Program image into the loop. Source FX is on the framed Source before the Audition and an Overdub.  
7. **Preview vs main** — the window asks for the Audition while cueing or overdubbing, and for the Program otherwise. The inset and the second window ask for the Audition: at the record opacity while idle, and at the write opacity while cueing or overdubbing.

---

## Quick file anchors

| Concern | Start here |
|---------|------------|
| Frame orchestration | `app/src/App.cpp` |
| Export on, off, cadence, and the frame it asks for | `app/src/io/Export.cpp` |
| What a control is, its default and range | `app/src/control/ControlTable.hpp` |
| What setting a control or pressing a button does | `app/src/control/Instrument.cpp` |
| When the Loop is written and with what | `app/src/looper/OverdubGate.cpp` |
| Which slots a frame fills, and when the banks swap | `app/src/looper/LoopPlan.cpp` |
| Source, Audition, Program, and which image is asked for | `app/src/gl/Compositor.cpp`, `app/src/gl/PictureChoice.cpp` |
| Applying that plan to the banks | `app/src/looper/LooperEngine.cpp` |
| Dual-bank storage | `app/src/buffer/RingBuffer.cpp` |
| Mac menus | `app/src/ui/MacMenus.mm` |
| Saved setup | `app/src/setup/SetupStore.cpp` |
| Sources / commit | `app/src/io/SourceController.cpp` |
| FX modes | `app/src/gl/FxPipeline.cpp` |
| Link stub vs real | `app/src/link/LinkBridge.cpp` |
| Build graph | `CMakeLists.txt`, `build.sh` |
