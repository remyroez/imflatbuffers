# ImFlatBuffers — ロードマップ / Roadmap

[日本語](#日本語) | [English](#english)

> **状態 / Status: 準備ツリー (`0.1.0`) / Preparation Tree (`0.1.0`)**  
> 現在このリポジトリにあるのは準備ツリー（[`CMakeLists.txt`](../CMakeLists.txt) の C++20 `INTERFACE` ターゲット、[`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp) のバージョン文字列、契約スキーマ [`schemas/demo.fbs`](../schemas/demo.fbs)、[`flake.nix`](../flake.nix)、[`docs/decisions.md`](./decisions.md)）のみです。  
> Dear ImGui 編集 UI、バッファ再構築、テスト、SDL3 サンプル、Emscripten ビルド、GitHub Pages への配信はすべて**未実装**です。本ロードマップは [`docs/decisions.md`](./decisions.md) で確定した範囲のみを段階化したものです。  
> This repository currently contains only the preparation tree. The Dear ImGui editor, buffer reconstruction, tests, SDL3 sample, Emscripten build, and GitHub Pages deployment are **not implemented yet**. This roadmap sequences strictly the scope locked in [`docs/decisions.md`](./decisions.md).

---

## 日本語

### 現在地: 準備ツリー（`0.1.0` — 2027-01-01）

* **整備済み:**
  * C++20 `INTERFACE` ターゲット `imflatbuffers`（[`CMakeLists.txt`](../CMakeLists.txt)、[`CMakePresets.json`](../CMakePresets.json)）
  * `imflatbuffers::version_string()`（[`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp)）
  * 契約スキーマ [`schemas/demo.fbs`](../schemas/demo.fbs)（`Catalog` / `Item`、`file_identifier "IMFB"`）
  * Nix Flake 開発環境（ネイティブ用 `default` シェルおよび Web 用 `web` シェル）
  * 確定事項記録 [`docs/decisions.md`](./decisions.md)、変更履歴 [`CHANGELOG.md`](../CHANGELOG.md)、MIT [`LICENSE`](../LICENSE)
  * `nix develop` での構成・ビルド・スキーマコンパイル確認（`cmake --preset debug`、`cmake --build --preset debug` が `ninja: no work to do.` で終了、`flatc --binary --schema` が `schemas/demo.fbs` を受理）
* **未着手（以後のマイルストーンで実装）:**
  * コア編集ライブラリ、ラウンドトリップテスト、SDL3 サンプル、Emscripten 結合、CI と GitHub Pages 配信

### マイルストーン 1: コアライブラリ（リフレクション走査・バッファ再構築・ImGui UI）

* CMake で依存ライブラリ（FlatBuffers Apache-2.0、Dear ImGui MIT）を、上流ライセンスを分離したままホスト用と後の WebAssembly 用で同じ版になるよう構成する。
* `include/imflatbuffers/` と `src/` に、SDL に依存しない C++20 コアライブラリを実装する。
* 実行時の `.bfbs` とデータバッファを検証・走査し、`flatbuffers::FlatBufferBuilder` で編集結果から新しい FlatBuffer を再構築する（文字列や `vector` のインプレース延長は行わない）。
* 初期バージョンの対象範囲を網羅する:
  * `bool`、8〜64 ビット符号付き・符号なし整数、`float`、`double`、`enum`、`string`、`struct`、`table`、それらの `vector`、`table` の入れ子
  * デフォルト値、`file_identifier`、サイズ接頭辞（size prefix）の有無
  * `deprecated` フィールドの表示と編集不可（読み取り専用）制御

### マイルストーン 2: ホストテストとサニタイザ検証

* `tests/` にラウンドトリップテストと境界テストを追加し、CMake の `IMFB_BUILD_TESTS=ON` を有効化できるよう更新する。
* `schemas/demo.fbs`（`Catalog` / `Item`、`file_identifier "IMFB"`）に加え、初期対象すべてのスカラー幅・サイズ接頭辞・デフォルト値・`deprecated` フィールド・不正バッファ拒否を検証する。
* `debug` プリセットおよび `sanitize` プリセット（AddressSanitizer / UndefinedBehaviorSanitizer）を `-Werror` 付きで通す。

### マイルストーン 3: ネイティブ SDL3 サンプル

* `samples/sdl3/` に SDL3 メインコールバック（`SDL_MAIN_USE_CALLBACKS`、`SDL_AppInit`、`SDL_AppIterate`、`SDL_AppEvent`、`SDL_AppQuit`）を用いたサンプルを実装し、`IMFB_BUILD_SAMPLE=ON` を有効化できるよう更新する。
* 描画は SDL3 の `SDL_Renderer` と Dear ImGui の SDL3 / `SDL_Renderer` バックエンドを接続する（関数シグネチャは取得した公式ヘッダで確認する）。
* ビルド時に `schemas/demo.fbs` を `flatc` で `.bfbs` へ変換し、ネイティブ環境でファイルパス指定による `.bfbs` とデータバッファの読み込み・書き出しを実装する。

### マイルストーン 4: Emscripten（WebAssembly）対応と GitHub Pages 配信

* `nix develop .#web`（Emscripten）で、ホスト用と同じ版の SDL3（zlib）・Dear ImGui（MIT）・FlatBuffers（Apache-2.0）ランタイムを用いた Web ビルドを構成する（Nix のネイティブ `sdl3` はリンクしない）。
* GitHub Pages の COOP/COEP 制約に合わせ、**シングルスレッド WebAssembly** としてビルドする。
* Emscripten のメモリ仮想ファイルシステム（`MEMFS`）を使い、ブラウザでの `.bfbs` / データバッファのファイル選択読み込みと、編集後バッファのダウンロード保存を実装する。
* CI と GitHub Pages 配信ワークフローを整備し、予定 URL `https://remyroez.github.io/imflatbuffers/`（**現在は未配信**）へ Web デモを公開する。

### 後回し項目（初期バージョン以降）

[`docs/decisions.md`](./decisions.md) の決定に従い、以下の機能は初期バージョンの完了後に検討します。

* `union` および `union` の `vector`
* FlexBuffers
* Dear ImGui のドッキング（docking）
* Dear ImGui のマルチビューポート（multi-viewport）

---

## English

### Current Baseline: Preparation Tree (`0.1.0` — 2027-01-01)

* **In place:**
  * C++20 `INTERFACE` target `imflatbuffers` ([`CMakeLists.txt`](../CMakeLists.txt), [`CMakePresets.json`](../CMakePresets.json))
  * `imflatbuffers::version_string()` ([`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp))
  * Contract schema [`schemas/demo.fbs`](../schemas/demo.fbs) (`Catalog` / `Item`, `file_identifier "IMFB"`)
  * Nix Flake development shells (`default` for native builds, `web` for Emscripten)
  * Locked decisions [`docs/decisions.md`](./decisions.md), [`CHANGELOG.md`](../CHANGELOG.md), and MIT [`LICENSE`](../LICENSE)
  * Preparation verification under `nix develop`: `cmake --preset debug` configures cleanly, `cmake --build --preset debug` exits with `ninja: no work to do.`, and `flatc --binary --schema` accepts `schemas/demo.fbs`
* **Not started yet (scheduled across the milestones below):**
  * Core reflection editor library, round-trip tests, SDL3 sample, Emscripten integration, CI, and GitHub Pages deployment

### Milestone 1: Core Library (Reflection Traversal, Buffer Rebuild, and ImGui UI)

* Configure CMake dependency acquisition for FlatBuffers (Apache-2.0) and Dear ImGui (MIT) while keeping upstream licenses separate and versions aligned between host and future WebAssembly builds.
* Implement the SDL-independent C++20 core library under `include/imflatbuffers/` and `src/`.
* Validate and traverse runtime `.bfbs` schemas and data buffers, rebuilding edited buffers from scratch with `flatbuffers::FlatBufferBuilder` (no in-place string or vector growth).
* Cover the full locked initial type scope:
  * `bool`, 8-bit to 64-bit signed and unsigned integers, `float`, `double`, `enum`, `string`, `struct`, `table`, vectors of those types, and nested tables
  * Default values, `file_identifier`, and buffers with or without a size prefix
  * Read-only display of `deprecated` fields

### Milestone 2: Host Tests and Sanitizer Gate

* Add round-trip and boundary tests under `tests/` and update CMake so `IMFB_BUILD_TESTS=ON` builds and runs them.
* Verify `schemas/demo.fbs` (`Catalog` / `Item`, `file_identifier "IMFB"`) along with all initial scalar widths, size prefixes, default values, `deprecated` fields, and invalid-buffer rejection.
* Pass both `debug` and `sanitize` (AddressSanitizer / UndefinedBehaviorSanitizer) presets with `-Werror`.

### Milestone 3: Native SDL3 Sample

* Implement `samples/sdl3/` using SDL3 main callbacks (`SDL_MAIN_USE_CALLBACKS`, `SDL_AppInit`, `SDL_AppIterate`, `SDL_AppEvent`, `SDL_AppQuit`) and update CMake so `IMFB_BUILD_SAMPLE=ON` builds the sample.
* Render through SDL3's `SDL_Renderer` paired with Dear ImGui's SDL3 and `SDL_Renderer` backends (verifying exact function signatures against the fetched official headers).
* Compile `schemas/demo.fbs` to `.bfbs` via `flatc` during the build and support path-based loading and saving of `.bfbs` and data buffers on native platforms.

### Milestone 4: Emscripten (WebAssembly) Build and GitHub Pages Deployment

* Under `nix develop .#web` (Emscripten), build the sample against matching versions of SDL3 (zlib), Dear ImGui (MIT), and FlatBuffers (Apache-2.0) without linking Nix's native `sdl3` package.
* Build as **single-threaded WebAssembly** so it runs on GitHub Pages without COOP/COEP headers.
* Use Emscripten's in-memory virtual filesystem (`MEMFS`) with browser file selection to load `.bfbs` and data buffers and browser downloads to export rebuilt buffers.
* Add CI and GitHub Pages deployment to publish the Web demo at `https://remyroez.github.io/imflatbuffers/` (**not live yet**).

### Deferred Items (Post-Initial Version)

Per [`docs/decisions.md`](./decisions.md), the following items remain deferred until after the initial milestones:

* `union` and vectors of `union`
* FlexBuffers
* Dear ImGui docking
* Dear ImGui multi-viewport
