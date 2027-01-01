# ImFlatBuffers

[日本語 (README.ja.md)](./README.ja.md)

> **Status: Preparation Tree (`0.1.0`)**  
> This repository currently contains **only the preparation tree**: the C++20 `INTERFACE` build skeleton, `imflatbuffers::version_string()` ([`include/imflatbuffers/version.hpp`](./include/imflatbuffers/version.hpp)), the contract schema ([`schemas/demo.fbs`](./schemas/demo.fbs)), Nix Flake shells, and architectural decisions.  
> **Not implemented yet:** the Dear ImGui reflection editor, FlatBuffer reconstruction, unit/round-trip tests, the SDL3 sample application, the Emscripten (WebAssembly) build, and deployment to GitHub Pages.

## Overview

**ImFlatBuffers** is a C++20 library in development that builds a Dear ImGui editor UI at runtime from a FlatBuffers binary schema (`.bfbs`) and a data buffer, then writes edits back by constructing a new FlatBuffer.

* **Runtime schema-driven:** Accepts arbitrary `.bfbs` schemas and data buffers at runtime without recompiling the library or requiring `flatc`-generated C++ object API headers for unknown schemas.
* **Windowing-independent core:** The library (`include/imflatbuffers/` and `src/`) targets standard C++20 (`CMAKE_CXX_EXTENSIONS OFF`) and does not depend on SDL. Window management, the event loop, and platform file I/O belong strictly to `samples/sdl3/`.

## Confirmed Editing Model

### Rebuild via `FlatBufferBuilder` (No In-Place Resizing)

Edits are applied by reading runtime reflection metadata (`reflection::Schema` from `.bfbs`) and constructing a **new buffer** using `flatbuffers::FlatBufferBuilder`. ImFlatBuffers does **not** grow strings or vectors in place inside an existing buffer.

### Initial Type Scope and Deferred Features

Per [`docs/decisions.md`](./docs/decisions.md), the initial milestone scope is fixed as follows:

* **Supported in the initial version:**
  * `bool`
  * 8-bit to 64-bit signed and unsigned integers (`byte` / `ubyte`, `short` / `ushort`, `int` / `uint`, `long` / `ulong`)
  * `float` and `double`
  * `enum`
  * `string`
  * `struct` and `table` (including nested tables)
  * `vector` of the supported types above
  * Default values, `file_identifier`, and buffers with or without a size prefix
  * `deprecated` fields (displayed as read-only / non-editable)
* **Deferred (out of scope for the initial version):**
  * `union` and vectors of `union`
  * FlexBuffers
  * Dear ImGui docking and multi-viewport

### Contract Schema (`schemas/demo.fbs`)

[`schemas/demo.fbs`](./schemas/demo.fbs) (`namespace imfb.demo`, `root_type Catalog`, `file_identifier "IMFB"`) defines `Catalog`, `Item`, `Vec2` (`struct`), and `ItemKind` (`enum`). `Catalog` and `Item` serve as the neutral contract dataset exercising the initial non-union paths in the sample—scalars, default values, enums, strings, structs, string vectors, table vectors, and recursive nested tables (`children: [Item]`). During the sample build, `schemas/demo.fbs` will be compiled to `.bfbs` by `flatc`.

## License Boundaries

* **Original code in this repository:** [MIT License](./LICENSE)
* **External dependencies (kept separate under their upstream licenses):**
  * **FlatBuffers:** Apache-2.0
  * **Dear ImGui:** MIT
  * **SDL (SDL3):** zlib

Dependency source code is **not** bundled (vendored) in this preparation tree, and upstream dependency notices are never stripped or relicensed under this repository's MIT license.

## Current Build and Verification

Native development uses the Nix Flake environment ([`flake.nix`](./flake.nix), or `direnv` via [`.envrc`](./.envrc)) rather than system/Homebrew packages.

In the current preparation tree, `IMFB_BUILD_TESTS` and `IMFB_BUILD_SAMPLE` default to `OFF` and CMake intentionally raises a `FATAL_ERROR` if either option is turned `ON` before its implementation sources arrive. Only the `imflatbuffers` C++20 `INTERFACE` target is configured today.

Verified commands in the preparation tree (confirmed on 2027-01-01 under `nix develop`):

```bash
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
nix develop -c flatc --binary --schema -o build/debug schemas/demo.fbs
```

* `cmake --preset debug` configures the Ninja build directory under `build/debug`.
* `cmake --build --preset debug` finishes with `ninja: no work to do.` because the preparation target is header-only (`INTERFACE`).
* `flatc --binary --schema` accepts `schemas/demo.fbs` and emits the binary schema (`*.bfbs` files are build outputs and ignored by Git).

## Planned Sample and Web Demo

> None of the sample or Web demo components below are implemented or deployed yet.

* **Shared SDL3 callback entry point:** `samples/sdl3/` will use SDL3 main callbacks (`SDL_MAIN_USE_CALLBACKS` with `SDL_AppInit`, `SDL_AppIterate`, `SDL_AppEvent`, and `SDL_AppQuit`) and render via `SDL_Renderer` paired with Dear ImGui's SDL3 and `SDL_Renderer` backends, avoiding blocking main loops on Emscripten.
* **Native file I/O:** The native build loads and saves `.bfbs` schemas and data buffers by file path.
* **Browser file I/O:** Because browsers cannot write directly to arbitrary host disk paths, the Web build (`nix develop .#web`) will stage files in Emscripten's in-memory virtual filesystem (`MEMFS`), load `.bfbs` and data buffers via browser file selection, and export rebuilt buffers via browser download.
* **Single-threaded WebAssembly:** GitHub Pages cannot serve the `Cross-Origin-Opener-Policy` / `Cross-Origin-Embedder-Policy` (COOP/COEP) headers required for `SharedArrayBuffer`, so the WebAssembly build will be single-threaded.
* **Planned Web demo URL:** `https://remyroez.github.io/imflatbuffers/` (**not live yet**).

## Documentation

* [日本語 README (`README.ja.md`)](./README.ja.md)
* [Locked Project Decisions (`docs/decisions.md`)](./docs/decisions.md)
* [Architecture (`docs/architecture.md`)](./docs/architecture.md)
* [Roadmap (`docs/roadmap.md`)](./docs/roadmap.md)
* [Changelog (`CHANGELOG.md`)](./CHANGELOG.md)
* [License (`LICENSE`)](./LICENSE)
