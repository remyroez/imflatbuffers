# ImFlatBuffers

[日本語 (README.ja.md)](./README.ja.md) | [Live Web Demo](https://remyroez.github.io/imflatbuffers/)

> **Status: `0.1.0` in development (M1–M4 + Audit P1 implemented & verified; untagged)**  
> **Implemented & verified:** C++20 reflection editor core library (`imflatbuffers`), 36 host tests (`imfb_tests`, including minimal headless `Draw()`), native and single-threaded WebAssembly SDL3 sample ([`samples/sdl3/`](./samples/sdl3/README.md)), unified GitHub Actions CI (`Linux debug/sanitize/release`, `Web`, `gitleaks`), and live GitHub Pages demo (`https://remyroez.github.io/imflatbuffers/`).

## Overview

**ImFlatBuffers** is a C++20 library that builds a Dear ImGui editor UI at runtime from a FlatBuffers binary schema (`.bfbs`) and a data buffer, then writes edits back by constructing a new FlatBuffer.

* **Runtime schema-driven:** Opens `.bfbs` schemas and data buffers at runtime without recompiling the library or requiring `flatc`-generated C++ object API headers.
* **Current schema scope notice:** Schemas containing `union`, vectors of `union`, fixed-length `array`, or 64-bit offsets / `Vector64` are **currently rejected** at `Load()` / `CreateEmpty()` with `ImFbErrorCode_UnsupportedType` (never partially opened). Shared tables in a FlatBuffer DAG are expanded into an independent tree on decode.
* **Windowing-independent core:** The library (`include/imflatbuffers.h` and `src/`) targets standard C++20 (`CMAKE_CXX_EXTENSIONS OFF`) with no SDL or OS file-dialog dependency. See [`samples/sdl3/README.md`](./samples/sdl3/README.md) for the standalone native/Web sample.

## Minimal Host Integration (Development Stage)

> **Current integration model:** ImFlatBuffers does not provide CMake `install()` / package config yet and currently `PUBLIC`-links its bundled Dear ImGui `v1.93.1` (`imfb_imgui`). Consume it via `add_subdirectory()` (with `flatc 25.12.19` on `PATH`), using the same `imfb_imgui` target rather than linking a separate ImGui version. Core/ImGui target split and host ImGui injection are planned before the first release tag.

```cpp
#include "imflatbuffers.h"
#include "imgui.h"

// Load a runtime .bfbs schema and data buffer once:
auto loaded = ImFlatBuffers::Document::Load(
    schema_bfbs_bytes, data_bytes,
    ImFlatBuffers::LoadOptions{.SizePrefixed = false, .CheckIdentifier = true});
if (!loaded) { /* inspect loaded.Error().Code / Detail */ }
ImFlatBuffers::Document doc = std::move(loaded).Value();

// Inside your existing ImGui frame & window:
if (ImGui::Begin("FlatBuffer Inspector")) {
  auto drawn = ImFlatBuffers::Draw(doc);
  if (drawn && doc.IsDirty()) {
    if (auto rebuilt = doc.RebuildAndCommit()) {
      // Save or send rebuilt.Value().Bytes
    }
  }
}
ImGui::End();
```

## Public API

All public symbols live in `namespace ImFlatBuffers` in the single ImGui-style header [`include/imflatbuffers.h`](./include/imflatbuffers.h):

* Version: `VersionMajor`, `VersionMinor`, `VersionPatch`, `VersionString()` (`"0.1.0"`)
* Errors: `ImFbErrorCode` (`ImFbErrorCode_Ok`, ...), `Error` (`Code`, `Detail`), `Result<T>` / `Result<void>` (`Success`, `Failure`, `Value`, `Error`; rvalue `Value()` returns by value so range-for on temporary results is safe)
* Types: `Document`, `LoadOptions` (`SizePrefixed`, `CheckIdentifier`), `Buffer` (`Bytes`, `SizePrefixed`), `ImFbPresence` (`ImFbPresence_Absent`, `ImFbPresence_Present`), `ImFbFieldKind` (`ImFbFieldKind_Bool`, ...), `FieldView`, `DrawResult`
* UI entry point: `Draw(Document&)`

Key contracts:

* `include/imflatbuffers.h` hides `Document` behind a PIMPL and includes **neither** FlatBuffers, Dear ImGui, nor SDL headers.
* Public API functions never throw; failed calls leave `Document` unchanged, and no-op successful mutations (`Clear` absent, `SetPresent` present, same-bytes scalar/string setters, same-length `VectorResize`, same-index `VectorSwap`) do not set `IsDirty()`.
* `Document::CreateEmpty()` succeeds even when the root table has `(required)` fields so a new document can be authored; save the output of `Rebuild()` / `RebuildAndCommit()` rather than `BaselineBytes()`.
* `Draw(Document&)` renders only the field tree inside an ImGui window owned by the caller (never calls `NewFrame`, `Render`, `Begin`, or `End`) and returns `ImFbErrorCode_NoImGuiContext` if no ImGui context is current.

## Editing Model and Type Scope

### Rebuild via `FlatBufferBuilder` (No In-Place Resizing)

Edits are kept in an in-memory tree (shared tables expand into independent nodes) and written out by constructing a **new buffer** with a fresh `flatbuffers::FlatBufferBuilder` (`ForceDefaults(true)`).

* **Absent vs. present defaults & optional scalars:** Absent fields are omitted on rebuild, while present fields (including scalars equal to their default, explicit optional scalars `= null`, empty strings, 0-length vectors, and empty tables) are written and stay distinguishable via `Presence()` after round-tripping. Absent optional scalars return 0-like values from getters; check `Presence()`.
* **`deprecated` fields:** Displayed read-only (`BeginDisabled` / `EndDisabled`) and rejected with `ImFbErrorCode_ReadOnly` on mutation calls. On rebuild, **`present` `deprecated` values are copied through unchanged, while `absent` `deprecated` fields are omitted**.

### Supported Types and Deferred Features

* **Supported:** `bool`, 8–64-bit signed/unsigned integers (`byte`–`ulong`), `float`, `double`, `enum`, optional scalars (`= null`), `string`, `struct`, `table` (nested up to depth 64), `vector` of those types, defaults, `(required)`, 4-byte `file_identifier`, explicit 32-bit size prefix (`LoadOptions::SizePrefixed`), and read-only `deprecated` copy-through.
* **Deferred / Rejected:** `union`, vectors of `union`, fixed-length `array`, 64-bit offsets / `Vector64` (rejected with `ImFbErrorCode_UnsupportedType`), FlexBuffers, Dear ImGui docking, and multi-viewport.

### Contract Schema (`schemas/demo.fbs`)

[`schemas/demo.fbs`](./schemas/demo.fbs) (`namespace imfb.demo`, `root_type Catalog`, `file_identifier "IMFB"`) defines `Catalog`, `Item`, `Vec2`, and `ItemKind`. Additional interactive schemas live in `schemas/` (`scalars`, `notes`, `settings`, `unsupported_union`), and test schemas live in `tests/schemas/`.

## Dependencies and License Boundaries

Dependencies are fetched via CMake `FetchContent` in [`cmake/imfb_dependencies.cmake`](./cmake/imfb_dependencies.cmake) pinned to verified commit SHAs (no vendoring, no `GIT_SHALLOW`). Upstream license notices stay intact and are never relicensed. Nix's `flatbuffers` and `sdl3` libraries are **not** linked; only the `flatc` executable (`25.12.19`) is taken from the environment.

| Component | Version / Commit SHA | License | When Fetched |
| :--- | :--- | :--- | :--- |
| ImFlatBuffers (original code) | This repository | [MIT](./LICENSE) | — |
| FlatBuffers | `v25.12.19` (`7e163021e59cca4f8e1e35a7c828b5c6b7915953`) | Apache-2.0 | Always |
| Dear ImGui | `v1.93.1` (`1ddd7ee13d12cf2663ca175141e38398fab39711`, non-docking) | MIT | Always (`imfb_imgui` static lib + `imgui_stdlib.cpp`) |
| SDL3 (sample only) | `release-3.4.22` (`4efb4a0d95e8187a77f2574d197e6843e483c5bf`) | zlib (bundled `yuv2rgb`: BSD 3-Clause) | Only when `IMFB_BUILD_SAMPLE=ON` |

## Build, Tests, and Sample

Enter the Nix Flake shell ([`flake.nix`](./flake.nix), or `direnv` via [`.envrc`](./.envrc)). CMake checks `flatc --version` at configure time and fails unless it matches `25.12.19`.

[`CMakePresets.json`](./CMakePresets.json) (`debug`, `sanitize`, `release`) enables both `IMFB_BUILD_TESTS=ON` and `IMFB_BUILD_SAMPLE=ON`:

```bash
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
nix develop -c ctest --preset debug --no-tests=error --output-on-failure

nix develop -c cmake --preset sanitize
nix develop -c cmake --build --preset sanitize
nix develop -c ctest --preset sanitize --no-tests=error --output-on-failure
```

To build only the library and the 36-case self-contained C++20 host tests (`imfb_tests`, including minimal headless ImGui `Draw()` tests) without SDL3:

```bash
nix develop -c cmake -S . -B build/core-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/core-debug
nix develop -c ctest --test-dir build/core-debug --no-tests=error --output-on-failure
```

For the native and WebAssembly SDL3 sample (`imfb_sample`), UI guide, and local Web preview instructions, see [`samples/sdl3/README.md`](./samples/sdl3/README.md) ([日本語](./samples/sdl3/README.ja.md)).

## Web Demo and CI

* **Live Web demo:** [https://remyroez.github.io/imflatbuffers/](https://remyroez.github.io/imflatbuffers/) (single-threaded WebAssembly built with `nix develop .#web`, shipping `THIRD_PARTY_LICENSES.txt`).
* **Unified CI:** [`.github/workflows/ci.yml`](./.github/workflows/ci.yml) runs Linux `Native (debug / sanitize / release)`, `Web (Emscripten single-threaded)` (including `THIRD_PARTY_LICENSES.txt` and `wasm-opt` verification), and full-history `gitleaks`, deploying to GitHub Pages only after all jobs pass on `main`.

## Verification Status and Known Limitations

* **Verified:** macOS arm64 (`debug` / `sanitize` / `release`, 36/36 tests, native sample, Web build + `wasm-opt`), Linux x86_64 CI (`debug` / `sanitize` / `release`, 36/36 tests, Web build + license checks + `wasm-opt`, `gitleaks`, live GitHub Pages), and desktop 1-browser manual Web demo verification (open/save/cancel/size-prefix/required guard/licenses, 2027-01-02).
* **Known limitations / not yet verified:**
  * `flatc 25.12.19` stores `default_integer` as signed 64-bit (`int64_t`), limiting `ulong` schema defaults above `INT64_MAX`.
  * Current scope assumes trusted developer/demo inputs (a shared-string expansion budget on decode is deferred to the next phase).
  * Windows builds/CI and manual Web checks on additional desktop/mobile browsers are not yet verified.

## Documentation & Security

* [日本語 README (`README.ja.md`)](./README.ja.md)
* [Sample README (`samples/sdl3/README.md`)](./samples/sdl3/README.md) / [日本語](./samples/sdl3/README.ja.md)
* [Locked Project Decisions (`docs/decisions.md`)](./docs/decisions.md)
* [Architecture (`docs/architecture.md`)](./docs/architecture.md)
* [Roadmap (`docs/roadmap.md`)](./docs/roadmap.md)
* [Changelog (`CHANGELOG.md`)](./CHANGELOG.md)
* [Security Policy (`SECURITY.md`)](./SECURITY.md)
* [Historical M1–M3 Contract Archive (`docs/m1-m3-plan.md`)](./docs/m1-m3-plan.md)
* [License (`LICENSE`)](./LICENSE)
