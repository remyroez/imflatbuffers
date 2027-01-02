# ImFlatBuffers — ロードマップ / Roadmap

[日本語](#日本語) | [English](#english)

> **状態 / Status: M1〜M4 および 2027-01-02 監査 P1 実装・検証済み（`0.1.0` 開発中・タグ未付与） / M1–M4 and 2027-01-02 Audit P1 Implemented & Verified (`0.1.0` in development, untagged)**  
> コアライブラリ、36 ケースのホストテスト、ネイティブ／Emscripten SDL3 サンプル、統合 CI、GitHub Pages 公開配信、および 2027-01-02 監査の P1 修正が完了しています。次フェーズ（Later）の API・パッケージ境界整理後に最初の Git タグを付与する予定です。  
> The core library, 36 host tests, native/Emscripten SDL3 sample, unified CI, live GitHub Pages demo, and 2027-01-02 audit P1 fixes are complete. The first Git release tag is planned after the next-phase API and packaging boundary cleanup.

---

## 日本語

### 完了済みマイルストーン（`0.1.0` 開発中）

#### マイルストーン 1: コアライブラリ（完了）
* [`include/imflatbuffers.h`](../include/imflatbuffers.h)（ImGui 準拠命名の単一公開ヘッダ、名前空間 `ImFlatBuffers`）と `src/` により、SDL 非依存の C++20 静的ライブラリ `imflatbuffers` を実装。
* 実行時の `.bfbs` とデータバッファを検証・走査し、`FlatBufferBuilder`（`ForceDefaults(true)`）で新しいバッファを再構築（インプレース延長なし、共有テーブルは独立編集できる木へ展開）。
* 初期対象型（`bool`、8〜64 ビット符号付き・符号なし整数、`float`、`double`、`enum`、optional スカラー `= null`、`string`、`struct`、`table`、入れ子 `table` 深度 64、それらの `vector`、既定値、`(required)`、`file_identifier`、サイズ接頭辞有無、`deprecated` 読み取り専用・値保持）と未対応型（`union` / `[union]` / 固定長 `array` / 64 ビットオフセット）の拒否を実装。

#### マイルストーン 2: ホストテストとサニタイザ検証（完了）
* 自前 C++20 ランナー `imfb_tests`（`tests/document_tests.cpp`、全 36 ケース）と `tests/schemas/` を実装し、macOS および Linux CI の `debug` / `sanitize`（ASan+UBSan）/ `release` すべてで `-Werror`・全件合格を確認。

#### マイルストーン 3: ネイティブ SDL3 サンプル（完了）
* `samples/sdl3/` に SDL3 メインコールバック（`SDL_MAIN_USE_CALLBACKS`）と `SDL_Renderer` + Dear ImGui バックエンドの `imfb_sample` を実装。埋め込み `demo.bfbs`、確認用スキーマ群、フレーム末尾自動再構築、およびメインスレッド専任 I/O・macOS シート再入防止付き非同期ファイルダイアログを整備。

#### マイルストーン 4: Emscripten（WebAssembly）・統合 CI・GitHub Pages（完了）
* `nix develop .#web`（Emscripten `6.0.9`）でシングルスレッド WebAssembly ビルド（`index.{html,js,wasm,data}` および `THIRD_PARTY_LICENSES.txt`）を実装し、`https://remyroez.github.io/imflatbuffers/` へ配信。
* 単一の [`.github/workflows/ci.yml`](../.github/workflows/ci.yml) で Linux `debug` / `sanitize` / `release`、`Web`（ライセンス 9 見出し・リンク・`wasm-opt` 検査）、`gitleaks` 全履歴スキャンを必須化し、全成功時のみ `main` から Pages デプロイする構成を稼働。

#### 監査対応 P1（2027-01-02 完了）
* 無変更操作の dirty 抑止、`Result<T>::Value() &&` の値返し化（range-for UB 修正）、コピー前サイズ上限チェック、`FetchContent` コミット SHA 固定（`GIT_SHALLOW` 削除）、`web` ジョブからの `pages: write` 削除、`THIRD_PARTY_LICENSES.txt` 自動生成、Web ファイル名保持・固着防止・16 MiB 誤選択ガード、`SECURITY.md` 追加、デスクトップ 1 ブラウザ手動検証、および全ドキュメント一本化を完了。

---

### 次フェーズ・将来対応（Later）

[`docs/audit-2027-01-02-plan.md`](./audit-2027-01-02-plan.md) に基づき、開発段階の現状では詰め込まず、着手条件が整った段階で順に進める項目:

1. **API・セキュリティ境界の整理（最初のリリース・タグ付け前）**
   * 共有文字列・vector のデコード前展開サイズ上限（`TableWalker` と `LimitCheck` の基準共有）
   * `DrawResult` への編集エラー統合（`State::unreported` と `Revert()` 後エラー残存の解消）
   * コア（`imflatbuffers`）と ImGui 描画（`imflatbuffers_imgui`）の CMake ターゲット分割、ホスト ImGui 注入（`IMFB_IMGUI_TARGET`）、および `install()` / CMake Package Config 整備
   * 上記完了後に最初の Git タグを付与
2. **スキーマ型範囲の段階拡張**
   * ルートから到達可能な型のみ未対応検査する判定改善
   * 固定長 `array` 対応
   * `union` および `union` の `vector` 対応（別途設計合意の上で着手）
3. **依存・ツール・プラットフォーム拡充**
   * FlatBuffers `v26.12.11` 追従（Nix `flatc` 世代と同時更新）
   * `flake.nix` の `hardeningDisable = [ "fortify" ]` の Linux 実測・見直し
   * サンプルの「読込時点へ戻す」および簡易 Undo
   * テストランナーの単一ケース指定、継続ファジング（libFuzzer 等）、`macos-latest` / Windows CI、`clang-format` / `clang-tidy` / `.editorconfig`

### 対象外（Won't Do）
* FlexBuffers、64 ビットオフセット / `Vector64`、共有テーブルの DAG 同一性保持、Dear ImGui のドッキングおよびマルチビューポート。

---

## English

### Completed Milestones (`0.1.0` in development)

* **M1 (Core Library):** Single public header [`include/imflatbuffers.h`](../include/imflatbuffers.h) (`namespace ImFlatBuffers`, C++20, SDL-independent), runtime `.bfbs` + buffer verification (`TableWalker` + `flatbuffers::Verify`), bottom-up rebuild via fresh `FlatBufferBuilder` (`ForceDefaults(true)`), full initial scalar/enum/optional/string/struct/table/vector/`deprecated` scope, and unsupported-type rejection.
* **M2 (Host Tests):** Self-contained C++20 runner `imfb_tests` (36 cases including optional scalars, no-op dirty, `CreateEmpty` + `(required)`, range-for lifetime, and minimal headless `Draw()`), passing `-Werror` in `debug`, `sanitize` (ASan+UBSan), and `release` on macOS and Linux CI.
* **M3 (Native SDL3 Sample):** SDL3 main-callback app (`samples/sdl3/`) with `SDL_Renderer`, Dear ImGui backends, embedded `demo.bfbs`, bundled test schemas, end-of-frame auto-rebuild, and re-entrancy-safe async file dialogs.
* **M4 (Emscripten WebAssembly, Unified CI & GitHub Pages):** Single-threaded WebAssembly build (`nix develop .#web`), browser `MEMFS` open/save, unified [`.github/workflows/ci.yml`](../.github/workflows/ci.yml) gating `https://remyroez.github.io/imflatbuffers/` on Linux `debug`/`sanitize`/`release`, `Web` (`wasm-opt` + license checks), and `gitleaks`.
* **2027-01-02 Audit P1:** No-op dirty suppression, by-value `Result<T>::Value() &&`, pre-copy size checks, commit-SHA `FetchContent` pins, `web` job permission tightening, build-generated `THIRD_PARTY_LICENSES.txt`, Web filename preservation / picker recovery / 16 MiB accidental-upload guard, `SECURITY.md`, desktop 1-browser manual verification, and documentation unification.

### Next Phase / Later

1. **Pre-release API & packaging boundaries (before first Git tag):** Shared-string/vector decode expansion budget, `DrawResult::EditError` redesign (removing `State::unreported`), CMake target split (`imflatbuffers` + `imflatbuffers_imgui`) + host ImGui injection (`IMFB_IMGUI_TARGET`) + `install()` / package config.
2. **Staged type-scope expansion:** Reachability-only unsupported-type check -> fixed-length `array` -> `union` -> `[union]`.
3. **Tooling & platforms:** Coupled FlatBuffers `v26.12.11` + Nix `flatc` bump, Linux `fortify` hardening check, sample Reset-to-loaded / simple Undo, single-case test filter, fuzzing, `macos-latest` / Windows CI, and formatter/linter configs.

### Out of Scope

* FlexBuffers, 64-bit offsets / `Vector64`, shared-table DAG identity preservation, Dear ImGui docking, and multi-viewport.
