# Changelog

## Unreleased (`0.1.0` in development)

コード上のバージョンは `0.1.0` を維持しています（Git タグは未付与。次フェーズの `DrawResult` 整理およびコア／ImGui ターゲット分離の完了後にタグ付け予定）。

### Added

* **M1（コアライブラリ・依存固定）:**
  * 単一公開ヘッダ `include/imflatbuffers.h`（名前空間 `ImFlatBuffers`、ImGui 準拠命名の `ImFbErrorCode_` / `ImFbPresence_` / `ImFbFieldKind_`、PascalCase メソッド・フィールド、PIMPL）と、SDL 非依存の C++20 静的ライブラリ `imflatbuffers`（`src/schema_model.cpp`, `src/codec.cpp`, `src/document.cpp`, `src/editor.cpp`）を実装した。
  * `cmake/imfb_dependencies.cmake` で FlatBuffers `v25.12.19`（Apache-2.0）、Dear ImGui `v1.93.1`（MIT、ドッキングなし、`imfb_imgui` 静的ライブラリ）、SDL `release-3.4.22`（zlib、`IMFB_BUILD_SAMPLE=ON` 時のみ）を `FetchContent` で取得し、configure 時に `flatc 25.12.19` を検証する構成を実装した。
  * 実行時 `.bfbs` とデータバッファの検証（`TableWalker` によるテーブル・文字列・ベクタの事前オフセット走査と深度 64 制限、`flatbuffers::Verify` / `VerifySizePrefixed`、4 バイト `file_identifier`、サイズ接頭辞検証、16 ビット vtable 上限・1,000,000 テーブル上限）、パス指定の編集 API、Dear ImGui フィールドツリー描画 `Draw(Document&)`、および新しい `flatbuffers::FlatBufferBuilder`（`ForceDefaults(true)`）による再構築を実装した。
  * `absent` と `present` 既定値・空文字列・空 `vector`・空 `table` の区別、optional スカラー（`= null`）往復、`deprecated` フィールドの読み取り専用制御（再構築時に `present` な値はそのまま写し、`absent` は書かない）、および `union` / `union` ベクタ / 固定長 `array` / 64 ビットオフセットの `ImFbErrorCode_UnsupportedType` 拒否を実装した。
* **M2（ホストテスト）:**
  * 外部テストフレームワーク非依存の自前 C++20 ランナー `imfb_tests`（`tests/document_tests.cpp`、全 36 ケース）と `tests/schemas/`（`coverage.fbs`, `legacy.fbs`, `current.fbs`, `optional.fbs`, `union.fbs`, `union_vector.fbs`, `fixed_array.fbs`）を追加し、`CMakePresets.json`（`debug` / `sanitize` / `release`）から CTest 実行できるよう構成した。
  * 2027-01-02 監査 P1 として、無変更操作 dirty 抑止、ルート `(required)` 付き `CreateEmpty()`（`schemas/notes.fbs`）、optional スカラー（値 0 の列挙子を持たない `enum` 含む）、一時 `Result::Value()` の range-for 寿命、および最小ヘッドレス ImGui `Draw()` の回帰テストを追加した。
* **M3（ネイティブ SDL3 サンプル）:**
  * `samples/sdl3/` に SDL3 メインコールバック（`SDL_MAIN_USE_CALLBACKS`）と `SDL_Renderer` + Dear ImGui SDL3 / `SDL_Renderer` バックエンドを用いた `imfb_sample` を追加した。`demo.bfbs` の埋め込み起動、確認用スキーマ群（`scalars`, `notes`, `settings`, `unsupported_union`）、フレーム末尾の自動再構築、`Rebuild` / `Revert`、およびメインスレッド専任 I/O・macOS シート再入防止付きの非同期ファイルダイアログを実装した。
* **M4（Emscripten / WebAssembly・統合 CI / GitHub Pages）:**
  * `nix develop .#web`（Emscripten `6.0.9`）でシングルスレッド WebAssembly ビルド（COOP/COEP 不要、`index.html` / `index.js` / `index.wasm` / `index.data` / `THIRD_PARTY_LICENSES.txt`）に対応した。
  * `samples/sdl3/` に Emscripten 向け `MEMFS` 入出力（`<input type="file">` 読み込み・Blob ダウンロード）、5 スキーマの `/schemas/` プリロードと切替ドロップダウン、カスタム HTML シェル（`samples/sdl3/shell.html`）、およびライセンス自動収集スクリプト（`samples/sdl3/collect_licenses.cmake`）を追加した。
  * 単一の統合 GitHub Actions ワークフロー `.github/workflows/ci.yml`（Linux `debug` / `sanitize` / `release`、`Web (Emscripten single-threaded)`、`gitleaks` 全履歴スキャン、全検証通過後の `main` 限定 `Deploy to GitHub Pages`）を整備し、全 Action をコミット SHA で固定した。
  * `SECURITY.md`（GitHub Private Vulnerability Reporting 案内）を追加した。

### Fixed & Hardened (2027-01-02 Audit P1)

* **コア契約とバグ修正:**
  * 無変更の成功操作（absent への `Clear`、present への `SetPresent`、格納バイト同一の setter、同長 `VectorResize`、同一添字 `VectorSwap`）が `IsDirty()` を立てないよう修正（既存の dirty は維持、absent→既定値や `VectorResize(0)` は dirty）。
  * `Result<T>::Value() &&` を参照返し（`T&&`）から値返し（`T`）へ修正し、一時オブジェクト上の range-for による未定義動作（ASan `stack-use-after-scope`）を解消。
  * `Document::Load` / `CreateEmpty` で入力バッファのコピー前に最大長を検証するよう変更。
  * `src/schema_model.hpp` の重複 include を削除し、公開ヘッダの契約コメント（`IsDirty` / `BaselineBytes` / optional スカラー / `DrawResult::Edited`）を明確化。
* **Web サンプルと配布物:**
  * `THIRD_PARTY_LICENSES.txt`（ImFlatBuffers、FlatBuffers、Dear ImGui、ProggyClean / ProggyForever フォント、SDL、`yuv2rgb`、Emscripten ランタイム、musl libc の全 9 節）をビルド時自動生成し、`shell.html` に `Licenses` リンクを追加。
  * Web でアップロードした元ファイル名を表示およびダウンロード名に引き継ぐよう修正（ステータス文言も `Download started:` へ更新）。
  * Web ファイル選択で再クリック時に旧要求と `<input>` / 一時ファイルを破棄して差し替えるよう修正し、`cancel` 未発火時のボタン固着を解消。
  * Web 読込前に 16 MiB の誤選択ファイルサイズ上限ガードを追加。
* **依存・CI・文書:**
  * `cmake/imfb_dependencies.cmake` の 3 依存をタグ名から確認済みコミット SHA 固定（`GIT_SHALLOW` 削除）へ変更。
  * `.github/workflows/ci.yml` の `web` ジョブから `pages: write` を削除して書き込み権限を `deploy` のみへ完全分離し、Linux `release` プリセットおよび PR 段階での `THIRD_PARTY_LICENSES.txt` 9 見出し・リンク検証を追加。
  * `docs/decisions.md`、`docs/m1-m3-plan.md`（アーカイブ宣言）、`docs/architecture.md`、`docs/roadmap.md`、`AGENTS.md`、`CLAUDE.md`、および日英 README 群の記述を現行実装・CI 結果・デスクトップ 1 ブラウザ手動確認結果に合わせて一本化。

## Initial Scaffolding — 2027-01-01（`0.1.0` 準備ツリー）

* 公開リポジトリの初期雛形（C++20 インターフェース、Nix Flake、CMake プリセット、`schemas/demo.fbs`、初期決定記録、初期 README / 設計 / ロードマップ）を作成（この時点では編集コア・テスト・サンプル・Web・CI は未実装）。
