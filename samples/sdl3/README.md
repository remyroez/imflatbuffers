# ImFlatBuffers — SDL3 Sample (`imfb_sample`)

[日本語 (README.ja.md)](./README.ja.md) | [Library README](../../README.md)

A native sample host that pairs the windowing-independent `ImFlatBuffers` core library with **SDL3** (`release-3.4.22`, `SDL_Renderer`, and SDL3 async file dialogs) and **Dear ImGui** (`v1.93.1` non-docking backends).

## Build and Run

From the repository root inside the Nix Flake shell:

```bash
# Default Debug preset (builds library, tests, and imfb_sample)
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
./build/debug/samples/sdl3/imfb_sample
```

To build only the sample without tests, or with AddressSanitizer + UndefinedBehaviorSanitizer:

```bash
# Sample only (Debug)
nix develop -c cmake -S . -B build/sample -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/sample
./build/sample/samples/sdl3/imfb_sample

# Sample only (ASan + UBSan)
nix develop -c cmake -S . -B build/sample-sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sample-sanitize
./build/sample-sanitize/samples/sdl3/imfb_sample
```

`CMakeLists.txt` compiles `imgui_impl_sdl3.cpp` and `imgui_impl_sdlrenderer3.cpp` exclusively into `imfb_sample` (with upstream warnings suppressed) and links the fetched `SDL3::SDL3` static target (never Nix's `sdl3`).

## UI Guide

The sample opens a single fullscreen ImGui host window containing three regions:

### Toolbar

| Control | Action |
| :--- | :--- |
| **Open schema...** | Opens a `.bfbs` binary schema via OS file dialog and initializes an empty root document (`Document::CreateEmpty`) using the current `Size-prefixed` option. |
| **Open data...** | Opens a data buffer (`.bin` or `*`) and validates/loads it against the **currently loaded schema** (`Document::Load`). |
| **Save schema...** | Writes the active schema bytes (`Document::SchemaBytes()`) to disk. |
| **Save data...** | Rebuilds/validates the current buffer (guarding against missing `(required)` fields) and writes `Document::BaselineBytes()` to disk. |
| **Size-prefixed (next open)** | Controls `LoadOptions::SizePrefixed` for the next **Open schema...** or **Open data...** operation (never auto-detected). |
| **Rebuild** | Manually triggers `Document::RebuildAndCommit()` immediately. |
| **Revert** | Discards uncommitted edits via `Document::Revert()`. Enabled only while `IsDirty()` is true (for example, when an automatic rebuild fails). |

All four Open/Save buttons are disabled while a file dialog is pending or queued.

### Status Area

Displays:

* `dirty: yes/no` — whether uncommitted edits remain
* `<N> bytes` — current baseline buffer size
* `size prefix: yes/no` — whether the open document uses a 32-bit size prefix
* Last successful file operation (`Opened ...` / `Saved ...`)
* Rebuild errors (kept visible until a rebuild succeeds or is reverted)
* File dialog / load / save / edit errors (with a **Dismiss** button)

### Field Editor Tree

Rendered by `ImFlatBuffers::Draw(*document_)` inside a scrollable child region:

* **Presence controls:** Absent fields show `(absent)` and their schema default alongside a **Set** button. Present fields show a **Clear** button (omitted for `(required)` fields). `table`, `string`, and `vector` fields always display both **Set** and **Clear** (disabling whichever has no effect).
* **Type widgets:** `Checkbox` (`bool`), `InputScalar` (8–64-bit signed/unsigned ints, `float`, `double`), `BeginCombo` (`enum`), `InputText` (`string`), and collapsible `TreeNodeEx` (`struct`, `table`, nested tables).
* **Vectors:** Per-element rows with controls to add, delete, and swap adjacent elements.
* **`deprecated` fields:** Wrapped in `BeginDisabled` / `EndDisabled` with no **Set** or **Clear** buttons. Present deprecated values are copied through unchanged on rebuild; absent ones are omitted.

## Startup Data and Bundled Schemas

At build time, `samples/sdl3/CMakeLists.txt` compiles `schemas/demo.fbs` into `demo.bfbs` and embeds it into the executable via `embed_bfbs.cmake` so startup does not depend on the working directory.

On launch, `App::create_demo_document()` builds an initial `Catalog` document through the public API and commits it (`RebuildAndCommit()`):

* `title` = `"Demo"`, `revision` = `1` (present, distinct from schema default `0`)
* `items` length 1: `id` = `1`, `name` = `"Item"`, `kind` = `Tool`, `enabled` = `true`, `quantity` = `1`, `position` = `(0, 0)` (present), `tags` = `["demo"]`
* `items[0].score` and `items[0].children` remain **absent**
* `file_identifier`: `IMFB`, no size prefix

All schemas under `schemas/` are also compiled into `build/<preset>/samples/sdl3/schemas/` for easy interactive testing via **Open schema...**:

| File | `root_type` / Identifier | What It Exercises |
| :--- | :--- | :--- |
| `demo.bfbs` | `Catalog` / `IMFB` | Default startup catalog, `struct Vec2`, `[string]`, recursive `[Item]` |
| `scalars.bfbs` | `ScalarSample` / `SCLR` | All scalar widths (`bool`, `byte`–`ulong`, `float`, `double`), signed `enum`, `[int]`, `[float]`, defaults |
| `notes.bfbs` | `Notebook` / `NOTE` | `(required)` field, `(deprecated)` fields, `struct Date`, `enum Priority`, nested tables |
| `settings.bfbs` | `Settings` / none | Schema without `file_identifier`, `struct Color` (`ubyte`), nested `Window` table, `[string]` |
| `unsupported_union.bfbs` | `Envelope` / none | Expected rejection with `ImFbErrorCode_UnsupportedType` error display |

Note: `flatc 25.12.19` writes `ulong` defaults greater than `INT64_MAX` as `0` into `.bfbs`, so `scalars.fbs` keeps its default within `int64_t` range.

## SDL3 Integration Notes

### Main Callbacks (`main.cpp`)

The sample defines `SDL_MAIN_USE_CALLBACKS 1` before `<SDL3/SDL_main.h>` and implements `SDL_AppInit`, `SDL_AppEvent`, `SDL_AppIterate`, and `SDL_AppQuit` with no `main()` or blocking loop:

* `SDL_AppInit` initializes SDL video, creates the `SDL_Window` and `SDL_Renderer` (HiDPI-aware content scaling, VSync enabled), creates the Dear ImGui context (`IniFilename = nullptr`, docking and multi-viewport flags left off), and initializes `ImGui_ImplSDL3_InitForSDLRenderer` and `ImGui_ImplSDLRenderer3_Init`.
* `SDL_AppEvent` forwards events to `ImGui_ImplSDL3_ProcessEvent` and handles quit / window-close requests.
* `SDL_AppIterate` skips rendering while minimized, runs one ImGui + `SDL_Renderer` frame, and opens any queued file dialog **after** `SDL_RenderPresent()`.
* `SDL_AppQuit` tears down ImGui backends, the ImGui context, renderer, and window.

### Asynchronous File Dialogs and Re-Entrancy Safety (`file_dialogs.hpp`, `file_dialogs.cpp`, `main.cpp`)

* **Thread handoff:** `SDL_ShowOpenFileDialog` and `SDL_ShowSaveFileDialog` (`allow_many = false`; filters `bfbs`/`*` and `bin`/`*` with static storage) may invoke their callback off the main thread. The callback writes only strings into a mutex-protected `std::shared_ptr<Inbox>` (which also survives if the user quits while a dialog is open). All file I/O (`SDL_LoadFile` / `SDL_SaveFile`) and `Document` calls run on the main thread in `App::update()`.
* **Deferred launch outside the ImGui frame:** Calling AppKit modal sheets (`beginSheetModalForWindow:`) inside `ImGui::NewFrame()` .. `ImGui::Render()` pumps a nested macOS run loop during the sheet animation; SDL3's Cocoa live-resize timer can then re-enter `SDL_AppIterate()` and abort in `ImGui::ErrorCheckNewFrameSanityChecks()`. To prevent this:
  1. Toolbar buttons only record `requested_dialog_`.
  2. `SDL_AppIterate()` calls `App::present_pending_dialog(host->window)` **after** `ImGui::Render()` and `SDL_RenderPresent()`.
  3. `Host::in_iterate` with an RAII `IterateGuard` ignores any re-entrant `SDL_AppIterate()` while an outer iteration is active.

### Auto-Rebuild and `Save data...` Guard (`app.cpp`)

* At the end of `App::update()`, if `document_->IsDirty()` is true, `RebuildAndCommit()` runs automatically. Because edits commit on the same frame, `Revert` is normally disabled and becomes active only while a rebuild is failing.
* When opening a schema with `(required)` fields, `Document::CreateEmpty()` succeeds with those fields absent. Before writing data in **Save data...**, the sample calls `Document::Rebuild()` to verify the buffer is reloadable and reports `RequiredField` rather than writing an invalid file.

## WebAssembly (Emscripten) Build

The sample also builds as **single-threaded WebAssembly** (no COOP/COEP headers required) using the same `cmake/imfb_dependencies.cmake` tags under `nix develop .#web`:

```bash
nix develop .#web -c emcmake cmake -S . -B build/web -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop .#web -c cmake --build build/web
python3 -m http.server 8765 --bind 127.0.0.1 --directory build/web/samples/sdl3
```

* Uses `samples/sdl3/shell.html` and outputs `index.html`, `index.js`, `index.wasm` (~1.6 MB), `index.data` (all 5 sample `.bfbs` schemas preloaded into `MEMFS` at `/schemas/`), and `THIRD_PARTY_LICENSES.txt` (generated at build time by `samples/sdl3/collect_licenses.cmake` covering ImFlatBuffers, FlatBuffers, Dear ImGui + embedded ProggyClean/ProggyForever fonts, SDL3 + bundled `yuv2rgb`, Emscripten runtime, and musl libc, linked via the **Licenses** link in the bottom-right corner).
* Adds a **Load sample schema...** dropdown to switch between `demo.bfbs`, `scalars.bfbs`, `notes.bfbs`, `settings.bfbs`, and `unsupported_union.bfbs`.
* Uses a browser `<input type="file">` staged into `MEMFS` for **Open schema...** / **Open data...** (preserving the original uploaded filename, discarding any stale picker on re-click to prevent lock-ups, and rejecting files over 16 MiB as an accidental-upload guard for trusted demo inputs) and triggers a Blob download (`Download started: ...`) for **Save schema...** / **Save data...**.
* Unified CI and GitHub Pages deployment live in [`.github/workflows/ci.yml`](../../.github/workflows/ci.yml) (deploying to `https://remyroez.github.io/imflatbuffers/` only after Linux `debug`/`sanitize`/`release`, `Web`, and `gitleaks` all pass on `main`).

## Scope and Platform Notes

* **Verified on:**
  * macOS (arm64, Nix Flake `default` shell) — `debug` / `sanitize` / `release` builds, interactive editing, and open/save across the bundled schemas.
  * Linux (x86_64, GitHub Actions CI) — `debug` / `sanitize` / `release` builds and linking, single-threaded Emscripten build (`THIRD_PARTY_LICENSES.txt` + `wasm-opt`), and live GitHub Pages deployment (`https://remyroez.github.io/imflatbuffers/`).
  * Desktop Web browser (manual check on 2027-01-02, 1 browser) — `Open schema...` / `Open data...`, cancel recovery, `Save data...` / `Save schema...`, unmodified re-save byte match, `Size-prefixed`, `notes.bfbs` required-field guard, `Licenses` link, and zero console errors.
* **Not yet verified:** Windows, additional desktop browsers (e.g., Firefox / Safari beyond the tested browser), and mobile browsers.
