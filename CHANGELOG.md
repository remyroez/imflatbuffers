# Changelog

## Unreleased

`0.1.0` 開発中（統合ブランチ上、`main` 統合およびタグ付け前）。

### Added

* **M1（コアライブラリ・依存固定）:**
  * `cmake/imfb_dependencies.cmake` を追加し、`FetchContent` で FlatBuffers `v25.12.19`（Apache-2.0）、Dear ImGui `v1.93.1`（MIT、ドッキングなし、`imfb_imgui` 静的ライブラリ）、SDL `release-3.4.22`（zlib、`IMFB_BUILD_SAMPLE=ON` 時のみ）を固定取得する構成を実装した。configure 時に `flatc --version` の `25.12.19` 一致を検証し、macOS の Nix シェルにおける `/usr/bin/git` シム回避を追加した。
  * 公開ヘッダ 5 ファイル（`version.hpp`, `error.hpp`, `document.hpp`, `editor.hpp`, `imflatbuffers.hpp`）と静的ライブラリ `imflatbuffers`（`src/schema_model.cpp`, `src/codec.cpp`, `src/document.cpp`, `src/editor.cpp`、C++20、SDL 非依存）を実装した。
  * 公開 API を ImGui 準拠の命名規則へ統一した（単一ヘッダ `include/imflatbuffers.h`、名前空間 `ImFlatBuffers`、`ImFbErrorCode_` / `ImFbPresence_` / `ImFbFieldKind_`、PascalCase メソッド・フィールド名）。
  * 実行時 `.bfbs` とデータバッファの検証（`TableWalker` によるテーブル・文字列・ベクタの事前オフセット走査と深度 64 制限、`flatbuffers::Verify` / `VerifySizePrefixed`、4 バイト `file_identifier`、サイズ接頭辞検証）、パス指定の編集 API、Dear ImGui フィールドツリー描画 `Draw(Document&)`、および新しい `flatbuffers::FlatBufferBuilder`（`ForceDefaults(true)`）による再構築を実装した。
  * `absent` と `present` 既定値・空文字列・空 `vector`・空 `table` の区別、`deprecated` フィールドの読み取り専用制御（再構築時に `present` な値はそのまま写し、`absent` は書かない）、および `union` / `union` ベクタ / 固定長 `array` / 64 ビットオフセットの `ImFbErrorCode_UnsupportedType` 拒否を実装した。
  * 監査指摘を反映し、16 ビット vtable サイズ上限超過スキーマの拒否、再構築時の 1,000,000 テーブル上限検査、全文字列・ベクタオフセットの事前検証、描画 OOM 時の ImGui スタック整合・エラー繰り越し報告とボタン ID スコープ分離、リンク時の `-fno-sanitize-recover=all`、およびサンプル内上流 ImGui バックエンドへの警告抑制（`-w`）を追加した。
* **M2（ホストテスト）:**
  * `tests/document_tests.cpp` に外部テストフレームワーク非依存の自前 C++20 ランナー `imfb_tests`（26 ケース、監査後の回帰テスト 3 件 `vtable_offset_limit` / `table_count_limit` / `non_root_bad_offsets` を含む）と `tests/schemas/`（`coverage.fbs`, `legacy.fbs`, `current.fbs`, `union.fbs`, `union_vector.fbs`, `fixed_array.fbs`）を追加し、`IMFB_BUILD_TESTS=ON` で CTest 実行できるよう構成した。Debug（1.25 秒）および ASan+UBSan（3.10 秒、`-Werror` 付き）で全 26 ケースの通過を確認した。
* **M3（ネイティブ SDL3 サンプル）:**
  * `samples/sdl3/` に SDL3 メインコールバック（`SDL_MAIN_USE_CALLBACKS`）と `SDL_Renderer` + Dear ImGui SDL3 / `SDL_Renderer` バックエンドを用いた `imfb_sample` を追加した。ビルド時に埋め込んだ `demo.bfbs` から初期 `Catalog` バッファを構築し、フレーム末尾の自動再構築、`Rebuild` / `Revert`、およびメインスレッド専任 I/O の非同期 `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` を実装した。Debug および ASan+UBSan でのコンパイル・リンクを確認した。

* **M4（Emscripten / WebAssembly・CI / GitHub Pages ワークフロー）:**
  * `nix develop .#web`（Emscripten `6.0.9`）でシングルスレッド WebAssembly ビルド（COOP/COEP 不要、`index.html` / `index.js` / `index.wasm` / `index.data`）に対応した。
  * `samples/sdl3/` に Emscripten 向け `MEMFS` 入出力（`<input type="file">` 読み込み・Blob ダウンロード）、5 つの確認用スキーマの `/schemas/` プリロードと切替コンボ、カスタム HTML シェル（`samples/sdl3/shell.html`）を追加した。
  * `.github/workflows/ci.yml`（ネイティブ `debug` / `sanitize` + Web ビルド）および `.github/workflows/pages.yml`（GitHub Pages 配信）を追加した。
  * `cmake/imfb_dependencies.cmake` で `EMSCRIPTEN` 時に `SDL_PTHREADS=OFF` とし、`CMakeLists.txt` で Web 時の `IMFB_ENABLE_SANITIZERS=ON` を拒否するようにした。
  * `README.md` / `README.ja.md` / `samples/sdl3/README.md` / `samples/sdl3/README.ja.md` を更新した（GitHub Pages の実配信・CI 実行は push 後未確認）。

### Changed

* 日英の `README.md` / `README.ja.md`、`docs/architecture.md`、`docs/roadmap.md` を M1〜M3 の実装済み事実に合わせて更新し、`deprecated` フィールドの再構築記述（`present` は写し `absent` は書かない）と既知の制限・未検証事項を明記した。

### Pending / Not Yet Implemented

* `CMakePresets.json` の `IMFB_BUILD_TESTS` / `IMFB_BUILD_SAMPLE` を `ON` 化し、`debug` / `sanitize` プリセットで検証した。
* GitHub Actions 上での CI 実行および GitHub Pages の実配信（`https://remyroez.github.io/imflatbuffers/`）は push 後未確認。
* ブラウザでの `<input type="file">` / ダウンロード手動クリック、Linux / Windows / ネイティブ `Release` 環境は未検証。

## 0.1.0 — 2027-01-01

* 公開リポジトリの準備。C++20 のインターフェース、Nix Flake、CMake プリセット、サンプル用 `schemas/demo.fbs`、決定記録を追加した。
* 日英の README、設計（`docs/architecture.md`）、ロードマップ（`docs/roadmap.md`）を追加した。
* リフレクション編集、テスト、SDL3 サンプル、Emscripten、GitHub Pages 配信は未実装。
