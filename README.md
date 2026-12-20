# Video Looper

macOS desktop app: GPU video looper with live/file/webcam/shader sources, overdub blending + ADSR, optional FX, Ableton Link tempo, and `.mov` export.

**As-is map (architecture, loop, hotkeys, invariants):** see [`docs/architecture.md`](docs/architecture.md). Domain vocabulary: [`CONTEXT.md`](CONTEXT.md).

## Requirements

- macOS 11+
- CMake 3.24+
- Xcode command-line tools (OpenGL, AVFoundation, AppKit)
- Optional: [Ableton Link](https://github.com/Ableton/link) checkout next to this repo as `../link` (used by `build.sh`)

## Build & run

With Ableton Link (expects `../link`):

```bash
./build.sh
```

That configures with `-DUSE_ABLETON_LINK=ON`, builds `video_looper`, and launches:

`build/video_looper.app/Contents/MacOS/video_looper`

Without Link:

```bash
cmake -S . -B build
cmake --build build --target video_looper -j8
open build/video_looper.app
```

Override Link root: `LINK_ROOT=/path/to/link ./build.sh`

## Tests

Configure the project from the repo root. Run `ctest` in the build directory. `ctest` builds the C++ test programs, runs those programs, and runs the node gestures test. A failed check makes `ctest` exit non-zero.

```bash
cmake -S . -B build
cd build
ctest --output-on-failure
```

`./build.sh` still builds and launches only `video_looper`.

## Formatting

C++/ObjC++ under `app/src` follows `.clang-format` (uses Xcode's clang-format):

```bash
xcrun clang-format -i $(git ls-files 'app/src/*.cpp' 'app/src/*.hpp' 'app/src/*.mm')
```

## Layout

| Path | Contents |
|------|----------|
| `app/src/` | Application C++ / ObjC++ |
| `app/shaders/` | GLSL (hot-reloaded from source tree via `SHADER_DIR`) |
| `app/macos/Info.plist` | Bundle + camera privacy |
| `CMakeLists.txt` | Target, FetchContent GLFW/ImGui, optional Link |
| `CONTEXT.md` | Domain glossary |
| `docs/architecture.md` | Full as-is behavior & architecture |

## Quick controls

| Key | Action |
|-----|--------|
| Space | Hold to overdub into the loop |
| C | Hold to cue (preview overdub, no write) |
| U, ⌘K | Show or hide the connect card |
| V | Load a random Video from the Videos folder |
| 1–9, 0 | Record opacity |
| `[` `]` | Blend mode |
| `'` `\` | FX mode |

Play from the Web interface: scan the connect card's QR code with the iPad. The Mac menus hold the rest: **Looper** (Web interface URL, Videos folders, Open Video, Export file), **Link** (Ableton Link, Start/Stop Sync, quantum), and **Display** (Preview in a Corner, Preview in Its Own Window, Playheads).
