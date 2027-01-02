# ImFlatBuffers — 確定事項

English summary follows the Japanese section. This file is the project's locked decisions record. Narrative documents must follow it, and the authoritative public API contract is [`include/imflatbuffers.h`](../include/imflatbuffers.h).

最終更新: 2027-01-02（M1〜M4 および監査レポート `2027-01-02` の P1 対応を反映。`0.1.0` 開発中・タグ未付与）

## 状態

M1〜M4（C++20 リフレクション編集コアライブラリ、36 ケースのホストテスト、ネイティブ／WebAssembly SDL3 サンプル、統合 CI および GitHub Pages 配信）と、監査レポート（2027-01-02）の P1 項目（無変更編集の dirty 抑止、一時 `Result::Value()` の UB 修正、最小ヘッドレス `Draw()` テスト、`FetchContent` コミット SHA 固定、Pages ライセンス同梱、`SECURITY.md`、文書一本化）を実装・検証済みである。

公開 API の正は [`include/imflatbuffers.h`](../include/imflatbuffers.h) である。初期の設計契約である [`docs/m1-m3-plan.md`](./m1-m3-plan.md) は 2027-01-01 時点の歴史的記録としてアーカイブ扱いとする。

## プロダクト

ImFlatBuffers は、FlatBuffers のバイナリスキーマ（`.bfbs`）とデータバッファから Dear ImGui の編集 UI を実行時に組み立て、編集結果を新しい FlatBuffer として書き戻す C++20 ライブラリ（およびネイティブ／WebAssembly の SDL3 サンプル）である。

公開リポジトリ: `remyroez/imflatbuffers`  
配置: `/Volumes/Workspace/repos/github.com/remyroez/imflatbuffers`  
公開 Web デモ URL: `https://remyroez.github.io/imflatbuffers/`

## オーナー確認済みの決定

1. 自作コードのライセンスは MIT。FlatBuffers は Apache-2.0、Dear ImGui は MIT、SDL は zlib（同梱 `yuv2rgb` は BSD 3-Clause）のまま依存として分離し、それらのソースをこのライセンスへ書き換えない。Web / Pages のバイナリ配布では `THIRD_PARTY_LICENSES.txt` をビルド時自動生成して同梱する（自作、FlatBuffers、Dear ImGui、埋め込みフォント ProggyClean / ProggyForever、SDL、`yuv2rgb`、Emscripten ランタイム、musl libc）。
2. 編集はリフレクション情報をもとに新しいバッファを構築する。文字列や vector のその場延長はしない。共有テーブルはデコード時に独立編集できる木へ展開する。
3. ライブラリがスキーマを受け取る正は実行時のバイナリスキーマ（`.bfbs`）とデータバッファ。サンプルの `schemas/*.fbs` はビルド時に `flatc` で `.bfbs` にする。未知のスキーマを開くためにライブラリの再コンパイルは要らない。
4. 利用者向け文書は日英併記。英語は `README.md`、日本語は `README.ja.md`（サンプル側も `samples/sdl3/README.md` / `README.ja.md`）。
5. **到達範囲:** M1〜M4（コアライブラリ、36 ケースのホストテスト、ネイティブ／Emscripten シングルスレッド SDL3 サンプル、統合 GitHub Actions CI、GitHub Pages 配信）および 2027-01-02 監査 P1 を実装済み。バージョン番号は `0.1.0` のまま維持し、Git タグ付けは次フェーズ（`DrawResult` 整理およびコア／ImGui ターゲット分離）の完了後に行う。
6. **依存とテスト（2027-01-02 更新）:** FlatBuffers、Dear ImGui、SDL3 は `cmake/imfb_dependencies.cmake` で `FetchContent` により**確認済みコミット SHA で固定**取得する（`GIT_SHALLOW` は使わない）。テストランナーは gtest / Catch2 / doctest を使わない自前の C++20 ランナー（`imfb_tests`）とする。
7. **SDL3 サンプルの初期データとファイル入出力:** 起動時に `schemas/demo.fbs`（`Catalog` / `Item`、`file_identifier "IMFB"`）から作った初期バッファをメモリ上に置き、すぐ編集できる。ネイティブは SDL3 標準非同期ファイルダイアログ（`SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog`）、Web は `<input type="file">` 経由の `MEMFS` 読込と Blob ダウンロード（誤選択ガード上限 16 MiB）で行う。
8. **統合と push:** ワーカーは作業ブランチ／worktree にコミットし、`main` への統合と `origin` への push はオーナー確認の上で行う（2027-01-02 に PR/ブランチでの CI 先行確認を承認済み）。
9. **再構築:** サンプルでは編集があったフレームの末尾で自動再構築（`RebuildAndCommit()`）する。dirty 表示と手動 Rebuild / Revert ボタンを置く。インプレース延長は禁止し、毎回新しい `flatbuffers::FlatBufferBuilder` でバッファを作る。
10. **未設定とデフォルト:** absent とデフォルト値を表示上区別する。`table` / `string` / `vector` は設定とクリアができる。`deprecated` フィールドは読み取り専用表示とし、再構築時は `present` な値をそのまま写し、`absent` は書かない。無変更操作（absent への `Clear`、present への `SetPresent`、格納バイト同一の setter、同長 `VectorResize`、同一添字 `VectorSwap`）は `IsDirty()` を立てない。
11. **後回し（初期スコープ対象外）:** `union`、`union` の `vector`、固定長 `array`、64 ビットオフセット / `Vector64`、FlexBuffers、Dear ImGui のドッキング、マルチビューポート、共有文字列の展開サイズ上限（現段階は開発者・デモ用の信頼済み入力前提）、`DrawResult` 拡張、コア／ImGui ターゲット分離と `install()`。
12. 脆弱性報告窓口として GitHub Private Vulnerability Reporting を有効化し、`SECURITY.md` に掲載する。

## 技術・構成の確定事項

### 言語と構成

* ライブラリ・テスト・サンプルはいずれも標準 C++20（`CMAKE_CXX_EXTENSIONS OFF`）。
* ウィンドウ、イベントループ、ファイルダイアログは `samples/sdl3/` だけが持つ。`include/imflatbuffers.h` と `src/` は SDL を include しない。
* ネイティブ開発環境は Nix Flake（[`flake.nix`](../flake.nix)、`direnv` の `use flake` または `nix develop`）。`default` シェルに `cmake`、`ninja`、`pkg-config`、`git`、`flatbuffers`（`flatc` 用）、`sdl3`（バージョン照合用）、`gitleaks` を含め、Linux では X11 / `libxcb`（SDL3 Vulkan X11 用）/ Wayland / `libGL` を揃える。任意依存（`alsa-lib`、`libdecor`、`dbus`、`libudev`）は未検証経路を増やさないため追加しない。`hardeningDisable = [ "fortify" ]` はコメントで理由未確認を明記し、将来 Linux 実測で再評価する。
* Web 用ツールチェーンは `nix develop .#web`（Emscripten `6.0.9`、`cmake`、`ninja`、`git`、`python3`、`flatbuffers`）。Emscripten の `binaryen 133 vs 132` 警告はツールチェーン由来として許容し、パッケージ上書きはしない。
* Nix のネイティブ `sdl3` や `flatbuffers` ライブラリはリンクしない。リンクするのは `FetchContent` の成果物だけである。依存ソースは vendoring せず、展開先の上流 LICENSE を維持する。

### ディレクトリ

| パス | 役割 |
| :--- | :--- |
| `include/imflatbuffers.h` | 単一公開ヘッダ（名前空間 `ImFlatBuffers`、ImGui 準拠命名、PIMPL） |
| `src/` | ライブラリ実装（`schema_model.cpp`, `codec.cpp`, `document.cpp`, `editor.cpp`）。SDL 非依存 |
| `samples/sdl3/` | SDL3 メインコールバックのネイティブ／Emscripten サンプル、`collect_licenses.cmake`、`shell.html` |
| `schemas/` | `demo.fbs`（契約スキーマ `IMFB`）および確認用スキーマ群（`scalars`, `notes`, `settings`, `unsupported_union`） |
| `tests/` | 自前 C++20 ホストテスト `imfb_tests`（36 ケース、ヘッドレス `Draw()` 含む）とテスト用スキーマ |
| `cmake/imfb_dependencies.cmake` | `flatc 25.12.19` 検証、macOS Nix `git` 回避、コミット SHA 固定の `FetchContent` |
| `.github/workflows/ci.yml` | 統合 CI（Linux `debug`/`sanitize`/`release`、Web シングルスレッド、`gitleaks`、条件付き `Deploy to GitHub Pages`） |
| `SECURITY.md` | 脆弱性報告方針（GitHub Private Vulnerability Reporting） |
| `docs/decisions.md` | 本ファイル（現行確定事項） |
| `docs/m1-m3-plan.md` | 2027-01-01 時点の M1〜M3 設計契約（歴史的アーカイブ） |

### 初期バージョンで扱う型

扱う: `bool`、8〜64 ビットの符号付き・符号なし整数、`float`、`double`、`enum`、optional スカラー（`= null`）、`string`、`struct`、`table`、それらの `vector`、`table` の入れ子（深度 64 まで）、デフォルト値、`(required)`、`file_identifier`、サイズ接頭辞の有無。

後回し・拒否: `union`、`union` の `vector`、固定長 `array`、64 ビットオフセット / `Vector64`（スキーマに含まれる場合は `Document::Load` / `CreateEmpty` が `ImFbErrorCode_UnsupportedType` で全体拒否する）、FlexBuffers、Dear ImGui のマルチビューポート・ドッキング。

`deprecated` フィールドは読み取り専用で表示する。再構築では、入力に存在した `deprecated` 値を変えずに写す。存在しなかった `deprecated` は書かない。UI・API から設定・クリア・変更はできない（`ImFbErrorCode_ReadOnly`）。

### FetchContent の固定コミット SHA

2027-01-01 に `git ls-remote --tags` で存在・剥がしコミットを確認し、2027-01-02 に `cmake/imfb_dependencies.cmake` をコミット SHA 固定（`GIT_SHALLOW` なし）へ移行した。

| 依存 | 参照タグ | 固定コミット SHA | ライセンス | 理由 |
| :--- | :--- | :--- | :--- | :--- |
| FlatBuffers | `v25.12.19` | `7e163021e59cca4f8e1e35a7c828b5c6b7915953` | Apache-2.0 | Nix の `flatc 25.12.19` と同一世代 |
| Dear ImGui | `v1.93.1` | `1ddd7ee13d12cf2663ca175141e38398fab39711` | MIT | ドッキングなしタグ（埋め込みフォント ProggyClean / ProggyForever を含む） |
| SDL | `release-3.4.22` | `4efb4a0d95e8187a77f2574d197e6843e483c5bf` | zlib（`yuv2rgb` は BSD 3-Clause） | `pkg-config --modversion sdl3` の `3.4.22` と整合、SDL3 ダイアログ API を含む |

上流の最新 FlatBuffers `v26.12.11` への追従は、Nix の `flatc` 版と `FetchContent` を同時に上げる別判断（Later）とする。configure 時に `flatc --version` が `25.12.19` を含まなければ失敗させる。

### 公開 API の要点（正は `include/imflatbuffers.h`）

* 単一公開ヘッダ [`include/imflatbuffers.h`](../include/imflatbuffers.h)、名前空間 `ImFlatBuffers`、ImGui 準拠命名（`ImFbErrorCode_` / `ImFbPresence_` / `ImFbFieldKind_`、PascalCase メソッド・フィールド）。内部ヘッダは `src/` に置く。
* 公開ヘッダは FlatBuffers・Dear ImGui・SDL のヘッダを include しない（`Document` は PIMPL）。
* 例外を出さず `Result<T>` / `ImFbErrorCode` で失敗を返す。`Result<T>::Value() &&` は値返しとし、一時オブジェクトへの range-for を安全にする。失敗時の `Value()` 呼び出しは診断出力して `std::abort()` する。
* 入口は `Document::Load` と `Document::CreateEmpty`。サイズ接頭辞の有無は `LoadOptions::SizePrefixed` で明示指定し、自動判定しない。
* `Document::CreateEmpty` はルートに未設定の `(required)` がある場合でも作成と `Revert()` を許す。保存時は `BaselineBytes()` を直接書かず、`Rebuild()` / `RebuildAndCommit()` の戻り値を使う。
* absent と「present かつ既定値」を `FlatBufferBuilder::ForceDefaults(true)` で往復後も区別する。optional スカラー（`= null`）は absent 時の getter が 0 相当を返し、`Presence()` で有無を区別する。
* 無変更の成功操作は `IsDirty()` を立てない（既存の dirty は維持する）。
* `Rebuild()` は基準バッファと `IsDirty()` を変えず、`RebuildAndCommit()` が成功したときだけ基準を更新して dirty を落とす。
* `Draw(Document&)` は `ImGui::NewFrame` / `Render` / ウィンドウの `Begin` / `End` を呼ばず、カレント ImGui コンテキストが無ければ `ImFbErrorCode_NoImGuiContext` を返す。`DrawResult::Edited` は編集操作の適用成功を表す。

### ビルド・CI・Pages

* `imflatbuffers` は C++20 静的ライブラリ（現時点では `flatbuffers` と `imfb_imgui` を `PUBLIC` リンク。コア／ImGui のターゲット分割および外部 ImGui 注入は最初の外部配布・タグ付け前の Later で行う）。
* 自作ターゲット（`imflatbuffers`, `imfb_tests`, `imfb_sample`）にのみ `-Wall -Wextra -Wpedantic` と `IMFB_WARNINGS_AS_ERRORS` の `-Werror` を付ける。サンプルがコンパイルする上流 ImGui バックエンド 2 ファイルは `-w` とする。
* `IMFB_ENABLE_SANITIZERS=ON` は `-fsanitize=address,undefined -fno-sanitize-recover=all` をコンパイル・リンク双方へ適用する（Emscripten 時はエラー）。
* `CMakePresets.json` の `debug` / `sanitize` / `release` はすべて `IMFB_BUILD_TESTS=ON`・`IMFB_BUILD_SAMPLE=ON`。
* CI は単一の [`.github/workflows/ci.yml`](../.github/workflows/ci.yml) に統合し、全 Action を検証済みコミット SHA で固定する。`Native (debug / sanitize / release)`、`Web (Emscripten single-threaded)`（5 成果物・ライセンス 9 見出し・リンク・`wasm-opt` 検査）、`gitleaks`（`fetch-depth: 0`）の全成功後、`main` の `push` / `workflow_dispatch` のみ `Deploy to GitHub Pages` を実行する。書き込み権限（`pages: write` / `id-token: write`）は `deploy` ジョブのみに限定する。

### 役割とモデル（恒常）

| 役割 | エージェント | モデル | effort | 使うとき |
| :--- | :--- | :--- | :--- | :--- |
| リーダー・指揮 | Grok または Antigravity (Gemini) | `grok-4.7` / 当セッション | `high` | オーナー指示に応じた仕様調整、計画統括、タスク分割、統合、公開判断 |
| 文書 | Antigravity (Gemini) | `gemini-4-carbon` / 当セッション | `high` | 日英 README、設計、ロードマップ、仕様整合 |
| コア実装 | Claude | `claude-opus-5-6` | `high` | リフレクション走査、バッファ再構築、ImGui 割り当て。手戻りが続くときだけ `xhigh` |
| サンプル・Web 実装 | Claude | `claude-sonnet-5-6` | `high` | SDL3 コールバック、ファイルダイアログ、Emscripten 結合 |
| 定型の小修正 | Claude | `claude-haiku-5-5` | `low` | 文言、整形、呼び出し側の小さな修正 |
| テストと監査 | Codex | `gpt-6.3-astra` | `high` | 再構築のラウンドトリップ、境界、ヘッドレス描画テスト、独立レビュー |
| 通常の補助実装 | Codex | `gpt-6.3-astra` | `medium` | CMake、CI、一般的なテスト追加 |
| 機械的な修正 | Codex | `gpt-6.2-sol` | `low` | 整形や定型の追随 |

※ Codex 等が利用上限や制約で停止した場合は、指揮担当の判断で Claude Sonnet (`claude-sonnet-5-6` / `high`) へ引き継いで検証・完了してよい。

### 既知の制限と後回しリスク

1. FlatBuffers `v26.12.11` 追従は Nix `flatc` 世代と一括更新するため Later。
2. Flake は C++ コンパイラ版を明示固定していない（ホスト / stdenv 依存）。
3. 共有文字列・vector の展開上限は未実装（現段階は開発者・デモ用の信頼済み入力前提。Later 優先項目）。
4. `Draw()` の混在編集エラー繰り越し（`State::unreported`）は API 整理フェーズ（Later）で `DrawResult` へ統合予定。
5. `imflatbuffers` は現在 `imfb_imgui` 1.93.1 を静的同梱しており、別版 ImGui を持つホストアプリ向けターゲット分離・`install()` は最初の外部配布前（Later）に行う。

## English summary

ImFlatBuffers is a C++20 library that builds a Dear ImGui editor UI at runtime from a FlatBuffers binary schema (`.bfbs`) and a data buffer, then writes edits back by building a fresh `FlatBufferBuilder` buffer (no in-place growth; shared tables expand into an independent tree). Original code is MIT; FlatBuffers (Apache-2.0), Dear ImGui (MIT, plus embedded ProggyClean/ProggyForever fonts), and SDL3 (zlib, plus bundled `yuv2rgb` BSD 3-Clause) are fetched without vendoring and never relicensed.

M1–M4 and the 2027-01-02 audit P1 work are implemented and verified (`0.1.0` in development, untagged until API/ImGui-split cleanup in the next phase):

* **Public API:** Authoritative contract is the single header [`include/imflatbuffers.h`](../include/imflatbuffers.h) (`namespace ImFlatBuffers`, PascalCase, PIMPL, no FlatBuffers/ImGui/SDL headers exposed). No-op mutations stay clean, `Result<T>::Value() &&` returns by value, `CreateEmpty()` permits missing root `(required)` fields (callers save `Rebuild()` output), and optional scalars work via `Presence()`. `docs/m1-m3-plan.md` is archived as a historical 2027-01-01 design lock.
* **Dependencies:** `cmake/imfb_dependencies.cmake` pins `FetchContent` to verified commit SHAs with no `GIT_SHALLOW`: FlatBuffers `7e163021e59cca4f8e1e35a7c828b5c6b7915953` (`v25.12.19`, matching Nix `flatc 25.12.19`), Dear ImGui `1ddd7ee13d12cf2663ca175141e38398fab39711` (`v1.93.1`), and SDL `4efb4a0d95e8187a77f2574d197e6843e483c5bf` (`release-3.4.22`).
* **Tests, Sample & Web:** `CMakePresets.json` (`debug`, `sanitize`, `release`) enables both `imfb_tests` (36 cases including optional scalars, no-op dirty, and minimal headless ImGui `Draw()`) and `imfb_sample` (native SDL3 + single-threaded Emscripten WebAssembly with `THIRD_PARTY_LICENSES.txt`, uploaded filename preservation, picker recovery, and a 16 MiB accidental-upload guard).
* **CI, Pages & Security:** Unified [`.github/workflows/ci.yml`](../.github/workflows/ci.yml) runs Linux `debug`/`sanitize`/`release`, single-threaded `Web` (verifying `THIRD_PARTY_LICENSES.txt` + `wasm-opt` with `contents: read` only), and `gitleaks`, gating `Deploy to GitHub Pages` (`pages: write` / `id-token: write` on `deploy` only) on `main`. `SECURITY.md` directs private vulnerability reports to GitHub Private Vulnerability Reporting.
* **Deferred (Later):** `union` / `[union]` / fixed `array` / `offset64` (rejected with `ImFbErrorCode_UnsupportedType`), shared-string expansion budget (current scope assumes trusted developer/demo inputs), `DrawResult` error field redesign, Core/ImGui target split + `install()`, FlatBuffers `v26.12.11` bump, sample Undo, fuzzing, and macOS/Windows CI.
