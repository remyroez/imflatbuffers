# ImFlatBuffers — ロードマップ / Roadmap

[日本語](#日本語) | [English](#english)

> **状態 / Status: 統合ブランチで M1〜M3 実装済み（`0.1.0`、`main` 統合前） / M1–M3 Implemented on Integration Branch (`0.1.0`, pre-`main` integration)**  
> マイルストーン 1〜3（コアライブラリ、ホストテスト、ネイティブ SDL3 サンプル）は統合ブランチ上で実装・ビルド検証済みです。`main` への統合、`CMakePresets.json` のオプション `ON` 化、およびマイルストーン 4（Emscripten / WebAssembly ビルドと GitHub Pages 配信）は未完了・未実装です。  
> Milestones 1–3 (core library, host tests, and native SDL3 sample) are implemented and build-verified on the integration branch. Merging to `main`, turning `CMakePresets.json` options `ON`, and Milestone 4 (Emscripten / WebAssembly build and GitHub Pages deployment) remain pending / unimplemented.

---

## 日本語

### 現在地（`0.1.0` 開発中 — 統合ブランチ）

* **実装・検証済み（M1〜M3、統合ブランチ上）:**
  * コアライブラリ `imflatbuffers`（`STATIC`、C++20、SDL 非依存、公開ヘッダ 5 ファイル）
  * 固定タグの `FetchContent` 依存管理（FlatBuffers `v25.12.19` Apache-2.0、Dear ImGui `v1.93.1` MIT、SDL `release-3.4.22` zlib）と `flatc 25.12.19` 検証
  * 自前 C++20 ホストテスト `imfb_tests`（26 ケース、Debug 1.25 秒および ASan+UBSan 3.10 秒で全件合格、`ctest` 登録済み）
  * ネイティブ SDL3 メインコールバックサンプル `imfb_sample`（Debug および ASan+UBSan のコンパイル・リンク確認済み。GUI 手動操作および実ファイルダイアログは未検証）
* **`main` 統合前に残っている作業:**
  * オーナー確認後の `CMakePresets.json`（`debug` / `sanitize` / `release`）における `IMFB_BUILD_TESTS` と `IMFB_BUILD_SAMPLE` の `ON` 化とプリセット経由での検証
  * `main` へのマージおよび `origin` への push（オーナー承認待ち）
* **未着手（M4 以降）:**
  * Emscripten（WebAssembly）対応、ブラウザ `MEMFS` 入出力、CI、GitHub Pages 配信
  * Linux、Windows、`Release` ビルド、および実機 GUI / ファイルダイアログの手動検証

### マイルストーン 1: コアライブラリ（実装済み — `main` 統合前）

* [`cmake/imfb_dependencies.cmake`](../cmake/imfb_dependencies.cmake) で FlatBuffers `v25.12.19`（Apache-2.0）と Dear ImGui `v1.93.1`（MIT、ドッキングなし、`imfb_imgui` 静的ライブラリ）を `FetchContent` で固定取得し、Nix のライブラリをリンクせず `flatc 25.12.19` のみを利用する構成を実装した。
* `include/imflatbuffers/` の 5 ヘッダ（`version.hpp`, `error.hpp`, `document.hpp`, `editor.hpp`, `imflatbuffers.hpp`）と `src/`（`schema_model.cpp`, `codec.cpp`, `document.cpp`, `editor.cpp`）により、SDL 非依存の C++20 静的ライブラリ `imflatbuffers` を実装した。
* 実行時の `.bfbs` とデータバッファを検証・走査し、`flatbuffers::FlatBufferBuilder`（`ForceDefaults(true)`）で新しいバッファを再構築する（インプレース延長なし）。
* 初期対象型（`bool`、8〜64 ビット符号付き・符号なし整数、`float`、`double`、`enum`、`string`、`struct`、`table`、入れ子 `table`（深度 64 まで）、それらの `vector`、既定値、`(required)`、`file_identifier`、サイズ接頭辞有無）と、`deprecated` フィールドの読み取り専用表示および再構築時ルール（`present` はそのまま写し、`absent` は書かない）を実装した。
* `union`、`union` の `vector`、固定長 `array`、64 ビットオフセット / `Vector64` を `ErrorCode::UnsupportedType` で拒否する。

### マイルストーン 2: ホストテストとサニタイザ検証（実装済み — `main` 統合前）

* `tests/document_tests.cpp` に外部テストフレームワークを使わない自前 C++20 ランナー `imfb_tests`（26 ケース、監査後の回帰テスト 3 件 `vtable_offset_limit` / `table_count_limit` / `non_root_bad_offsets` を含む）を実装し、`IMFB_BUILD_TESTS=ON` でビルド・CTest 実行できるよう構成した。
* `schemas/demo.fbs` と `tests/schemas/`（`coverage.fbs`, `legacy.fbs`, `current.fbs`, `union.fbs`, `union_vector.fbs`, `fixed_array.fbs`）により、全スカラー幅、`absent` と `present` 既定値／空文字列／空ベクタの区別、`deprecated` 読み取り専用と値保持、`(required)` 拒否、サイズ接頭辞、`file_identifier` 不一致、破損・途中切断バッファ、非ルート破損オフセット、深度超過、vtable オフセット上限、テーブル数上限、未対応型拒否を検証している。
* `-DIMFB_BUILD_TESTS=ON -DIMFB_WARNINGS_AS_ERRORS=ON` で Debug ビルド（1.25 秒）および ASan+UBSan（`-DIMFB_ENABLE_SANITIZERS=ON`、3.10 秒）ビルド＋ `ctest` の全 26 ケース合格を確認している。

### マイルストーン 3: ネイティブ SDL3 サンプル（実装済み — `main` 統合前、GUI 手動操作は未検証）

* `samples/sdl3/` に SDL3 メインコールバック（`SDL_MAIN_USE_CALLBACKS`、`SDL_AppInit` / `SDL_AppEvent` / `SDL_AppIterate` / `SDL_AppQuit`）のネイティブサンプル `imfb_sample` を実装し、`IMFB_BUILD_SAMPLE=ON` で SDL `release-3.4.22`（zlib）を取得・リンクできるよう構成した。
* `SDL_Renderer` と Dear ImGui `v1.93.1` の `imgui_impl_sdl3` / `imgui_impl_sdlrenderer3` バックエンドを接続した。
* ビルド時に `schemas/demo.fbs` を `flatc` で `.bfbs` 化して埋め込み、起動時に公開 `Document` API で初期 `Catalog` バッファを構築する。フレーム末尾の自動再構築、`Rebuild` / `Revert`、およびメインスレッド専任 I/O の非同期 `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` を実装した。
* Debug および ASan+UBSan でのコンパイル・リンクを検証済み（GUI の手動操作および実 OS ファイルダイアログの検証は未実施）。

### マイルストーン 4: Emscripten（WebAssembly）対応と GitHub Pages 配信（未実装）

* `nix develop .#web`（Emscripten）で、`cmake/imfb_dependencies.cmake` の同じ固定タグ（SDL3 zlib、Dear ImGui MIT、FlatBuffers Apache-2.0）を用いた Web ビルドを構成する（Nix のネイティブ `sdl3` はリンクしない）。
* GitHub Pages の COOP/COEP 制約に合わせ、**シングルスレッド WebAssembly** としてビルドする。
* Emscripten のメモリ仮想ファイルシステム（`MEMFS`）を使い、ブラウザでの `.bfbs` / データバッファのファイル選択読み込みと、編集後バッファのダウンロード保存を実装する。
* CI（Linux / Windows / `Release` / Web 検証を含む）と GitHub Pages 配信ワークフローを整備し、予定 URL `https://remyroez.github.io/imflatbuffers/`（**現在は未配信**）へ Web デモを公開する。

### 後回し項目（初期バージョン以降）

[`docs/decisions.md`](./decisions.md) の決定に従い、以下の機能は引き続き初期バージョン対象外とします。

* `union` および `union` の `vector`
* 固定長 `array`
* FlexBuffers
* Dear ImGui のドッキング（docking）
* Dear ImGui のマルチビューポート（multi-viewport）

---

## English

### Current Baseline (`0.1.0` in development — Integration Branch)

* **Implemented & build-verified (M1–M3 on integration branch):**
  * Core C++20 `STATIC` library `imflatbuffers` (SDL-independent, 5 public headers)
  * Pinned `FetchContent` dependencies (FlatBuffers `v25.12.19` Apache-2.0, Dear ImGui `v1.93.1` MIT, SDL `release-3.4.22` zlib) and `flatc 25.12.19` version check
  * Self-contained C++20 host test runner `imfb_tests` (26 cases, all passing in Debug 1.25 s and ASan+UBSan 3.10 s via CTest)
  * Native SDL3 main-callback sample `imfb_sample` (Debug and ASan+UBSan compile/link verified; interactive GUI and real OS file dialogs not yet manually verified)
* **Remaining before closing M1–M3 on `main`:**
  * Switching `IMFB_BUILD_TESTS` and `IMFB_BUILD_SAMPLE` to `ON` in `CMakePresets.json` (`debug` / `sanitize` / `release`) and running preset verification after owner approval
  * Merging to `main` and pushing to `origin` (awaiting owner approval)
* **Not started yet (M4 and later):**
  * Emscripten (WebAssembly) build, browser `MEMFS` file I/O, CI, and GitHub Pages deployment
  * Verification on Linux, Windows, `Release` builds, and interactive GUI / OS file dialog testing

### Milestone 1: Core Library (Implemented — Pre-`main` Integration)

* Configured pinned `FetchContent` in [`cmake/imfb_dependencies.cmake`](../cmake/imfb_dependencies.cmake) for FlatBuffers `v25.12.19` (Apache-2.0) and Dear ImGui `v1.93.1` (MIT, non-docking `imfb_imgui` static library), linking no Nix libraries and requiring `flatc 25.12.19`.
* Implemented the SDL-independent C++20 static library `imflatbuffers` across five public headers (`version.hpp`, `error.hpp`, `document.hpp`, `editor.hpp`, `imflatbuffers.hpp`) and four `src/` units (`schema_model.cpp`, `codec.cpp`, `document.cpp`, `editor.cpp`).
* Implemented runtime `.bfbs` and data buffer verification/traversal and full bottom-up buffer reconstruction via a fresh `flatbuffers::FlatBufferBuilder` (`ForceDefaults(true)`, no in-place growth).
* Covered the locked initial type scope (`bool`, 8–64-bit signed/unsigned integers, `float`, `double`, `enum`, `string`, `struct`, `table`, nested tables up to depth 64, vectors of those types, defaults, `(required)`, `file_identifier`, optional size prefix) and read-only `deprecated` handling (`present` values copied through unchanged on rebuild, `absent` values omitted).
* Rejected `union`, vectors of `union`, fixed-length `array`, and 64-bit offsets / `Vector64` with `ErrorCode::UnsupportedType`.

### Milestone 2: Host Tests and Sanitizer Gate (Implemented — Pre-`main` Integration)

* Added the hand-written C++20 runner `imfb_tests` (`tests/document_tests.cpp`, 26 cases including 3 post-audit regression tests `vtable_offset_limit`, `table_count_limit`, and `non_root_bad_offsets`, no external test framework) wired to CTest under `IMFB_BUILD_TESTS=ON`.
* Exercised `schemas/demo.fbs` and `tests/schemas/` (`coverage.fbs`, `legacy.fbs`, `current.fbs`, `union.fbs`, `union_vector.fbs`, `fixed_array.fbs`) for all scalar widths, absent vs. present defaults/empty strings/empty vectors, `deprecated` read-only and copy-through behavior, `(required)` enforcement, size prefixes, `file_identifier` mismatch, truncated/corrupt buffers, non-root bad offsets, depth limits, vtable offset limits, table count limits, and unsupported-type rejection.
* Verified Debug (1.25 s) and ASan+UBSan (`-DIMFB_ENABLE_SANITIZERS=ON`, 3.10 s) builds with `-DIMFB_WARNINGS_AS_ERRORS=ON` and `ctest` (26/26 passed).

### Milestone 3: Native SDL3 Sample (Implemented — Pre-`main` Integration; Interactive GUI Unverified)

* Implemented `samples/sdl3/` (`imfb_sample`) using SDL3 main callbacks (`SDL_MAIN_USE_CALLBACKS`, `SDL_AppInit` / `SDL_AppEvent` / `SDL_AppIterate` / `SDL_AppQuit`) and conditional `FetchContent` of SDL `release-3.4.22` (zlib) under `IMFB_BUILD_SAMPLE=ON`.
* Connected `SDL_Renderer` with Dear ImGui `v1.93.1`'s `imgui_impl_sdl3` and `imgui_impl_sdlrenderer3` backends.
* Embedded build-time compiled `demo.bfbs`, built the startup `Catalog` buffer in memory through the public `Document` API, added end-of-frame auto-rebuild (`Rebuild` / `Revert`), and wired asynchronous `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` with main-thread-only file I/O and `Document` access.
* Verified Debug and ASan+UBSan compilation and linking (interactive GUI operation and real OS file dialogs are not yet manually verified).

### Milestone 4: Emscripten (WebAssembly) Build and GitHub Pages Deployment (Not Implemented)

* Build under `nix develop .#web` (Emscripten) reusing the same `cmake/imfb_dependencies.cmake` tags (SDL3 zlib, Dear ImGui MIT, FlatBuffers Apache-2.0) without linking Nix's native `sdl3`.
* Build as **single-threaded WebAssembly** so it runs on GitHub Pages without COOP/COEP headers.
* Use Emscripten's in-memory virtual filesystem (`MEMFS`) with browser file selection and browser downloads to load and save `.bfbs` and data buffers.
* Add CI (covering Linux, Windows, `Release`, and Web builds) and GitHub Pages deployment to publish the Web demo at `https://remyroez.github.io/imflatbuffers/` (**not live yet**).

### Deferred Items (Post-Initial Version)

Per [`docs/decisions.md`](./decisions.md), the following items remain out of scope for the initial version:

* `union` and vectors of `union`
* Fixed-length `array`
* FlexBuffers
* Dear ImGui docking
* Dear ImGui multi-viewport
