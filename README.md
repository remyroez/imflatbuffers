# ImFlatBuffers

[日本語 (README.ja.md)](./README.ja.md)

> **Status: M1–M3 Implemented on Integration Branch (`0.1.0`, pre-`main` integration)**  
> **Implemented:** The C++20 reflection editor core library (`imflatbuffers`), 26 host round-trip and boundary tests (`imfb_tests`), and the native SDL3 sample (`imfb_sample`) with pinned `FetchContent` dependencies.  
> **Not yet completed / Not implemented:** Merging into `main`, switching `CMakePresets.json` test/sample options to `ON`, and M4 (Emscripten / WebAssembly build, browser `MEMFS` file I/O, CI, and GitHub Pages deployment).

## Overview

**ImFlatBuffers** is a C++20 library that builds a Dear ImGui editor UI at runtime from a FlatBuffers binary schema (`.bfbs`) and a data buffer, then writes edits back by constructing a new FlatBuffer.

* **Runtime schema-driven:** Accepts arbitrary `.bfbs` schemas and data buffers at runtime without recompiling the library or requiring `flatc`-generated C++ object API headers for unknown schemas.
* **Windowing-independent core:** The library (`include/imflatbuffers/` and `src/`) targets standard C++20 (`CMAKE_CXX_EXTENSIONS OFF`) and does not include or depend on SDL. Window management, the event loop, and OS file dialogs live strictly in `samples/sdl3/`.

## Public API

All public symbols live in `namespace imflatbuffers` across five headers:

| Header | Purpose |
| :--- | :--- |
| [`include/imflatbuffers/version.hpp`](./include/imflatbuffers/version.hpp) | `version_major`, `version_minor`, `version_patch`, `version_string()` (`"0.1.0"`) |
| [`include/imflatbuffers/error.hpp`](./include/imflatbuffers/error.hpp) | `ErrorCode`, `Error`, `Result<T>`, and `Result<void>` (non-throwing error reporting) |
| [`include/imflatbuffers/document.hpp`](./include/imflatbuffers/document.hpp) | `Document`, `LoadOptions`, `Buffer`, `Presence`, `FieldKind`, `FieldView`, `DrawResult` |
| [`include/imflatbuffers/editor.hpp`](./include/imflatbuffers/editor.hpp) | `draw(Document&)` (the only public header that includes `<imgui.h>`) |
| [`include/imflatbuffers/imflatbuffers.hpp`](./include/imflatbuffers/imflatbuffers.hpp) | Convenience umbrella header including the four headers above |

* `document.hpp` hides its implementation behind a PIMPL and includes **neither** FlatBuffers, Dear ImGui, nor SDL headers.
* Public API functions do not throw; errors are returned via `Result<T>` / `ErrorCode` and failed calls leave the `Document` unchanged.
* `Document` exposes `load()` / `create_empty()`, path-based inspection and editing (using `.` and decimal `[n]`, e.g. `items[0].position.x`, with `""` for root `fields()`), `presence()` / `set_present()` / `clear()`, `dirty()` / `revert()`, and `rebuild()` / `rebuild_and_commit()`.
* `draw(Document&)` renders only the field tree inside an ImGui window owned by the caller (it never calls `NewFrame`, `Render`, `Begin`, or `End`) and returns `ErrorCode::NoImGuiContext` if no ImGui context is current.

## Editing Model and Type Scope

### Rebuild via `FlatBufferBuilder` (No In-Place Resizing)

Edits are kept in memory and written out by constructing a **new buffer** with a fresh `flatbuffers::FlatBufferBuilder` (`ForceDefaults(true)`). ImFlatBuffers never grows strings or vectors in place inside an existing buffer.

* **Absent vs. present defaults:** Absent fields are omitted during rebuild, while present fields (including scalars set to their schema default, empty strings, 0-length vectors, and empty tables) are written and remain distinguishable via `presence()` after round-tripping.
* **`deprecated` fields:** Displayed as read-only in the UI (`BeginDisabled` / `EndDisabled`) and rejected with `ErrorCode::ReadOnly` on any mutation API call. On rebuild, **`present` `deprecated` values are copied through unchanged, while `absent` `deprecated` fields are omitted**.

### Supported Types and Deferred Features

* **Supported in M1–M3:**
  * `bool`
  * 8-bit to 64-bit signed and unsigned integers (`byte` / `ubyte`, `short` / `ushort`, `int` / `uint`, `long` / `ulong`)
  * `float` and `double`
  * `enum`
  * `string`
  * `struct` and `table` (including nested tables up to depth 64)
  * `vector` of the supported types above
  * Default values, `(required)` field checks, 4-byte `file_identifier`, and optional 32-bit size prefix (`LoadOptions::size_prefixed`, explicit rather than auto-detected)
  * `deprecated` fields (read-only; present values preserved unchanged on rebuild, absent values omitted)
* **Deferred / Rejected (out of scope for M1–M3):**
  * `union`, vectors of `union`, and fixed-length `array` (as well as 64-bit offsets / `Vector64`) — rejected during `load` / `create_empty` with `ErrorCode::UnsupportedType`
  * FlexBuffers
  * Dear ImGui docking (`IMGUI_ENABLE_DOCKING` is not defined) and multi-viewport

### Contract Schema (`schemas/demo.fbs`)

[`schemas/demo.fbs`](./schemas/demo.fbs) (`namespace imfb.demo`, `root_type Catalog`, `file_identifier "IMFB"`) defines `Catalog`, `Item`, `Vec2` (`struct`), and `ItemKind` (`enum`). It exercises scalars, defaults, enums, strings, inline structs, string/table vectors, and recursive nested tables (`children: [Item]`). Additional widths, `double`, `(required)`, `(deprecated)`, size-prefixed buffers, and rejected schemas are covered under `tests/schemas/`.

## Dependencies and License Boundaries

Dependencies are fetched via CMake `FetchContent` in [`cmake/imfb_dependencies.cmake`](./cmake/imfb_dependencies.cmake) rather than vendored. Upstream license notices stay intact in the fetch tree and are never relicensed. Nix's `flatbuffers` and `sdl3` libraries are **not** linked; only the `flatc` executable (`25.12.19`) is taken from the Nix shell.

| Component | Source / Pin | License | When Fetched |
| :--- | :--- | :--- | :--- |
| ImFlatBuffers (original code) | This repository | [MIT](./LICENSE) | — |
| FlatBuffers | `v25.12.19` | Apache-2.0 | Always |
| Dear ImGui | `v1.93.1` (non-docking) | MIT | Always (built as static `imfb_imgui` with `misc/cpp/imgui_stdlib.cpp`) |
| SDL (SDL3) | `release-3.4.22` | zlib | Only when `IMFB_BUILD_SAMPLE=ON` |

## Build, Tests, and Native Sample

Enter the Nix Flake shell ([`flake.nix`](./flake.nix), or `direnv` via [`.envrc`](./.envrc)). CMake checks `flatc --version` at configure time and fails unless it matches `25.12.19`.

> **Note on presets:** [`CMakePresets.json`](./CMakePresets.json) (`debug`, `sanitize`, `release`) currently keeps `IMFB_BUILD_TESTS=OFF` and `IMFB_BUILD_SAMPLE=OFF` until `main` integration. Pass `-DIMFB_BUILD_TESTS=ON` and/or `-DIMFB_BUILD_SAMPLE=ON` explicitly to build tests or the sample.

### Core Library and Host Tests (`imfb_tests`)

Tests use a self-contained C++20 runner (`tests/document_tests.cpp`, 26 test cases, no external test framework) registered with CTest as `imfb_tests`.

```bash
# Debug build + tests (-Werror on project targets)
nix develop -c cmake -S . -B build/debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/debug
nix develop -c ctest --test-dir build/debug --output-on-failure

# ASan + UBSan build + tests
nix develop -c cmake -S . -B build/sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sanitize
nix develop -c ctest --test-dir build/sanitize --output-on-failure
```

### Native SDL3 Sample (`imfb_sample`)

```bash
# Debug build
nix develop -c cmake -S . -B build/sample -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/sample

# ASan + UBSan build
nix develop -c cmake -S . -B build/sample-sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sample-sanitize
```

`samples/sdl3/` uses SDL3 main callbacks (`SDL_MAIN_USE_CALLBACKS`, no `main()`), renders with `SDL_Renderer` + Dear ImGui's SDL3 and `SDL_Renderer` backends, embeds build-time compiled `demo.bfbs`, constructs an editable startup `Catalog` buffer in memory via the public `Document` API, auto-commits edits at the end of edited frames (with `Rebuild` and `Revert` controls), and provides `Open schema...` / `Open data...` / `Save schema...` / `Save data...` through asynchronous `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` (with all file I/O and `Document` calls on the main thread).

## Known Limitations and Unverified Items

* **`ulong` defaults above `INT64_MAX` (`flatc 25.12.19`):** FlatBuffers' reflection schema stores `default_integer` as signed 64-bit (`int64_t`), so `ulong` schema default values exceeding `INT64_MAX` are a known limitation with `flatc 25.12.19`.
* **macOS Nix shell `git` shim:** Inside `nix develop` on macOS, `/usr/bin/git` (`xcrun` shim) can fail because Nix points `DEVELOPER_DIR` at an SDK-only directory without `git`. [`cmake/imfb_dependencies.cmake`](./cmake/imfb_dependencies.cmake) automatically falls back to resolving `git` via `xcode-select -p` (with `DEVELOPER_DIR` unset) unless a working `GIT_EXECUTABLE` is already provided.
* **Not yet verified:**
  * Interactive GUI operation and real OS open/save file dialogs in `imfb_sample` (sample verification covers compilation and linking only).
  * Linux, Windows, `Release` builds, and Emscripten / WebAssembly builds (`nix develop .#web`).

## Planned Web Demo (M4 — Not Implemented Yet)

> Emscripten / WebAssembly support and GitHub Pages deployment are **not implemented or live yet**.

* **Browser build (`nix develop .#web`):** Planned to reuse `cmake/imfb_dependencies.cmake` with the same dependency tags as native builds, targeting single-threaded WebAssembly (GitHub Pages does not serve COOP/COEP headers required for `SharedArrayBuffer`).
* **Browser file I/O:** Planned to stage `.bfbs` and data buffers in Emscripten `MEMFS`, load via browser file selection, and export via browser download.
* **Planned Web demo URL:** `https://remyroez.github.io/imflatbuffers/` (**not live yet**).

## Documentation

* [日本語 README (`README.ja.md`)](./README.ja.md)
* [Locked Project Decisions (`docs/decisions.md`)](./docs/decisions.md)
* [M1–M3 Implementation Contract (`docs/m1-m3-plan.md`)](./docs/m1-m3-plan.md)
* [Architecture (`docs/architecture.md`)](./docs/architecture.md)
* [Roadmap (`docs/roadmap.md`)](./docs/roadmap.md)
* [Changelog (`CHANGELOG.md`)](./CHANGELOG.md)
* [License (`LICENSE`)](./LICENSE)
