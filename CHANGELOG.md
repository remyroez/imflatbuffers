# Changelog

## Unreleased

`0.1.0` 開発中（統合ブランチ上、`main` 統合およびタグ付け前）。

### Added

* **M1（コアライブラリ・依存固定）:**
  * `cmake/imfb_dependencies.cmake` を追加し、`FetchContent` で FlatBuffers `v25.12.19`（Apache-2.0）、Dear ImGui `v1.93.1`（MIT、ドッキングなし、`imfb_imgui` 静的ライブラリ）、SDL `release-3.4.22`（zlib、`IMFB_BUILD_SAMPLE=ON` 時のみ）を固定取得する構成を実装した。configure 時に `flatc --version` の `25.12.19` 一致を検証し、macOS の Nix シェルにおける `/usr/bin/git` シム回避を追加した。
  * 公開ヘッダ 5 ファイル（`version.hpp`, `error.hpp`, `document.hpp`, `editor.hpp`, `imflatbuffers.hpp`）と静的ライブラリ `imflatbuffers`（`src/schema_model.cpp`, `src/codec.cpp`, `src/document.cpp`, `src/editor.cpp`、C++20、SDL 非依存）を実装した。
  * 実行時 `.bfbs` とデータバッファの検証（`TableWalker` による事前テーブル走査と深度 64 制限、`flatbuffers::Verify` / `VerifySizePrefixed`、4 バイト `file_identifier`、サイズ接頭辞検証）、パス指定の編集 API、Dear ImGui フィールドツリー描画 `draw(Document&)`、および新しい `flatbuffers::FlatBufferBuilder`（`ForceDefaults(true)`）による再構築を実装した。
  * `absent` と `present` 既定値・空文字列・空 `vector`・空 `table` の区別、`deprecated` フィールドの読み取り専用制御（再構築時に `present` な値はそのまま写し、`absent` は書かない）、および `union` / `union` ベクタ / 固定長 `array` / 64 ビットオフセットの `ErrorCode::UnsupportedType` 拒否を実装した。
* **M2（ホストテスト）:**
  * `tests/document_tests.cpp` に外部テストフレームワーク非依存の自前 C++20 ランナー `imfb_tests`（23 ケース）と `tests/schemas/`（`coverage.fbs`, `legacy.fbs`, `current.fbs`, `union.fbs`, `union_vector.fbs`, `fixed_array.fbs`）を追加し、`IMFB_BUILD_TESTS=ON` で CTest 実行できるよう構成した。Debug および ASan+UBSan（`-Werror` 付き）で全 23 ケースの通過を確認した。
* **M3（ネイティブ SDL3 サンプル）:**
  * `samples/sdl3/` に SDL3 メインコールバック（`SDL_MAIN_USE_CALLBACKS`）と `SDL_Renderer` + Dear ImGui SDL3 / `SDL_Renderer` バックエンドを用いた `imfb_sample` を追加した。ビルド時に埋め込んだ `demo.bfbs` から初期 `Catalog` バッファを構築し、フレーム末尾の自動再構築、`Rebuild` / `Revert`、およびメインスレッド専任 I/O の非同期 `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` を実装した。Debug および ASan+UBSan でのコンパイル・リンクを確認した。

### Changed

* 日英の `README.md` / `README.ja.md`、`docs/architecture.md`、`docs/roadmap.md` を M1〜M3 の実装済み事実に合わせて更新し、`deprecated` フィールドの再構築記述（`present` は写し `absent` は書かない）と既知の制限・未検証事項を明記した。

### Pending / Not Yet Implemented

* `CMakePresets.json` の `IMFB_BUILD_TESTS` / `IMFB_BUILD_SAMPLE` は `main` 統合時に `ON` 化する予定で、現在は `OFF` のまま。
* M4（Emscripten / WebAssembly ビルド、`MEMFS` 入出力、CI、GitHub Pages 配信）は未実装。
* GUI の手動操作、実 OS ファイルダイアログ、Linux / Windows / `Release` / Emscripten 環境は未検証。

## 0.1.0 — 2027-01-01

* 公開リポジトリの準備。C++20 のインターフェース、Nix Flake、CMake プリセット、サンプル用 `schemas/demo.fbs`、決定記録を追加した。
* 日英の README、設計（`docs/architecture.md`）、ロードマップ（`docs/roadmap.md`）を追加した。
* リフレクション編集、テスト、SDL3 サンプル、Emscripten、GitHub Pages 配信は未実装。
