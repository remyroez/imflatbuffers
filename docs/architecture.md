# ImFlatBuffers — アーキテクチャ / Architecture

[日本語](#日本語) | [English](#english) | [確認した公式資料 / Official References](#確認した公式資料--official-references)

> **状態 / Status: M1〜M4 および 2027-01-02 監査 P1 実装・検証済み（`0.1.0` 開発中・タグ未付与） / M1–M4 and 2027-01-02 Audit P1 Implemented & Verified (`0.1.0` in development, untagged)**  
> コアライブラリ（`imflatbuffers`、単一公開ヘッダ `include/imflatbuffers.h`）、ホストテスト 36 ケース（`imfb_tests`、ヘッドレス `Draw()` 含む）、ネイティブおよびシングルスレッド Emscripten サンプル（`imfb_sample`）、コミット SHA 固定の `FetchContent`、統合 CI（`.github/workflows/ci.yml`）と GitHub Pages 配信は実装・検証済みです。  
> The core library (`imflatbuffers`, single public header `include/imflatbuffers.h`), 36 host tests (`imfb_tests`, including minimal headless `Draw()`), native and single-threaded Emscripten sample (`imfb_sample`), commit-SHA-pinned `FetchContent`, unified CI (`.github/workflows/ci.yml`), and live GitHub Pages deployment are implemented and verified.

---

## 日本語

### 1. レイヤ分離とディレクトリ構成

ImFlatBuffers は、ウィンドウや OS ファイルダイアログを持たない **C++20 コアライブラリ**（`imflatbuffers`、静的ライブラリ）と、SDL3 / Emscripten で描画およびファイル入出力を担う **サンプルアプリ**（`imfb_sample`）を明確に分離しています。

| パス | 役割 | 実装状況・依存境界 |
| :--- | :--- | :--- |
| `include/imflatbuffers.h` | 単一公開ヘッダ（名前空間 `ImFlatBuffers`、ImGui 準拠命名、C++20） | 実装済み。PIMPL で FlatBuffers / ImGui / SDL を隠蔽。SDL 非依存 |
| `src/` | `schema_model.cpp`、`codec.cpp`、`document.cpp`、`editor.cpp` と内部ヘッダ | 実装済み。`STATIC` ライブラリ `imflatbuffers`（現時点では `flatbuffers` と `imfb_imgui` を `PUBLIC` リンク、SDL 非依存） |
| `cmake/imfb_dependencies.cmake` | `flatc 25.12.19` 検証、macOS Nix `git` 回避、コミット SHA 固定の `FetchContent` | 実装済み。ネイティブと Emscripten の双方で同一コミットを使用 |
| `tests/` | 自前 C++20 ランナー `imfb_tests`（36 ケース）と網羅・optional・拒否用スキーマ | 実装済み。外部テストフレームワークなし（ヘッドレス `Draw()` テストを含む） |
| `samples/sdl3/` | SDL3 メインコールバックアプリ（`main.cpp`, `app.cpp`, `file_dialogs.cpp`, `shell.html`, `embed_bfbs.cmake`, `collect_licenses.cmake`） | ネイティブ・Emscripten 双方実装済み。`SDL3::SDL3` と ImGui SDL3 / `SDL_Renderer` バックエンドを使用 |
| `schemas/` | `demo.fbs`（契約スキーマ `Catalog` / `Item`、`IMFB`）および確認用スキーマ群 | ビルド時に `flatc --binary --schema` で `.bfbs` へ変換 |
| `.github/workflows/ci.yml` | 統合 CI（Linux `debug`/`sanitize`/`release`、Web、`gitleaks`、条件付き Pages デプロイ） | 実装・稼働済み。全 Action をコミット SHA 固定 |
| `SECURITY.md` | 脆弱性報告方針（GitHub Private Vulnerability Reporting） | 整備済み |
| `docs/decisions.md` / `docs/m1-m3-plan.md` | 現行確定事項 / 2027-01-01 時点の M1〜M3 歴史的アーカイブ | `include/imflatbuffers.h` と `docs/decisions.md` が現行の正 |

ライブラリ・テスト・サンプルはすべて標準 C++20（`CMAKE_CXX_EXTENSIONS OFF`）でビルドします。

### 2. 公開 API 構成

公開インターフェースは単一ヘッダ [`include/imflatbuffers.h`](../include/imflatbuffers.h)（名前空間 `ImFlatBuffers`）に集約しています。

* **バージョン:** `VersionMajor`（`0`）、`VersionMinor`（`1`）、`VersionPatch`（`0`）、`VersionString()`（`"0.1.0"`）。
* **エラーと結果:** `ImFbErrorCode`（`ImFbErrorCode_Ok`, `EmptyInput`, `InvalidSchema`, `InvalidBuffer`, `IdentifierMismatch`, `UnsupportedType`, `UnknownPath`, `TypeMismatch`, `OutOfRange`, `RequiredField`, `ReadOnly`, `DepthExceeded`, `NoImGuiContext`, `Internal`）、`Error`（`Code`, `Detail`）、`Result<T>` / `Result<void>`（`Success`, `Failure`, `Value`, `Error`）。
  * 公開関数は例外を外へ出しません。`Result<T>::Value() &&` は値返し（`T`）として一時オブジェクトへの range-for を安全にし、失敗時に `Value()` を呼ぶと診断出力のうえ `std::abort()` で停止します。
* **文書と編集:** `LoadOptions`（`SizePrefixed = false`, `CheckIdentifier = true`）、`Buffer`（`Bytes`, `SizePrefixed`）、`ImFbPresence`（`ImFbPresence_Absent` / `ImFbPresence_Present`）、`ImFbFieldKind`（`ImFbFieldKind_Bool`, ...）、`FieldView`、`DrawResult`（`Edited`）、およびムーブ専用 PIMPL クラス `Document`。
  * 入口は `Document::Load` と `Document::CreateEmpty`。
  * パスは `.` 区切りと 10 進添字 `[n]`（例: `items[0].position.x`）。`Fields("")` がルート `table` のフィールド一覧（宣言順）を返します。
  * 失敗した操作は `Document` を変更せず、無変更の成功操作（absent への `Clear`、present への `SetPresent`、格納バイト同一の setter、同長 `VectorResize`、同一添字 `VectorSwap`）は `IsDirty()` を立てません（既存の dirty は維持）。
  * `Rebuild()` は基準バッファと `IsDirty()` を変えず、`RebuildAndCommit()` は成功時のみ基準バッファを更新して `dirty` を落とします。`Revert()` は最後の `Load` / `CreateEmpty` / 成功した `RebuildAndCommit` の基準へ戻します。
  * `CreateEmpty()` 直後はルートテーブルに未設定の `(required)` フィールドがある間 `BaselineBytes()` を `Load()` できないため、保存には `Rebuild()` / `RebuildAndCommit()` の戻り値を使います。
  * optional スカラー（`= null`）は absent 時の getter が 0 相当を返し、`Presence()` で有無を区別します。
* **描画エントリ:** `Result<DrawResult> Draw(Document&)`。`ImGui::NewFrame`、`Render`、ホストウィンドウの `Begin` / `End` は呼ばず、カレント ImGui コンテキストが無ければ `ImFbErrorCode_NoImGuiContext` を返します。`DrawResult::Edited` は編集操作が適用成功したかを表します（`IsDirty()` とは独立）。

### 3. 実行時スキーマ駆動と編集・再構築モデル

#### 3.1 スキーマ検証と内部モデル構築（`src/schema_model.cpp`）

入力の正は実行時に渡される `.bfbs` とデータバッファであり、未知スキーマを開くために `flatc` 生成 C++ オブジェクト API を前提としません。

1. 入力コピー前にサイズ上限を確認し、`.bfbs` を `reflection::VerifySchemaBuffer` で検証して `reflection::GetSchema` で `reflection::Schema` を取得します。
2. `compile_schema()` が `SchemaModel` へ変換し、`UType` / `Union` / `Array` / `Vector64` / `offset64` を含むスキーマを `ImFbErrorCode_UnsupportedType` で全体拒否します（部分的には開きません）。
3. `struct` のアライメント・サイズ・自己参照・入れ子深度（`max_nesting = 64`）、vtable オフセットの妥当性・16 ビット vtable サイズ上限・重複を検証し、フィールド一覧をオフセット順（宣言順）へ並べ替えます。

#### 3.2 データバッファ検証とデコード（`src/codec.cpp`）

1. 入力コピー前に最大長・最小長を確認し、`LoadOptions::SizePrefixed` が真のときは先頭 32 ビットのサイズ接頭辞が `data.size() - 4` と一致することを検証します（サイズ接頭辞の有無は自動判定しません）。
2. `flatbuffers::Verify` / `flatbuffers::VerifySizePrefixed` を呼ぶ前に独自の `TableWalker` でテーブル・文字列・ベクタの全オフセットを走査し、`DepthExceeded`（64 段超）と `InvalidBuffer` を先に切り分けます。
3. 続けて `flatbuffers::Verify` または `flatbuffers::VerifySizePrefixed` でスキーマ整合性を検証し、`CheckIdentifier` が真かつスキーマに 4 バイト `file_identifier` がある場合は `flatbuffers::BufferHasIdentifier` で確認します（不一致は `ImFbErrorCode_IdentifierMismatch`）。
4. 検証済みバッファを `GetAnyRoot` / `GetAnySizePrefixedRoot` で読み取り、各フィールドの `present` 状態を保持するメモリ上の独立した `Node` ツリーへデコードします（FlatBuffers バイナリ内の共有テーブル参照は、パスごとに独立編集できるよう木へ展開されます）。

#### 3.3 新規バッファ再構築（`src/codec.cpp`、インプレース延長なし）

既存バッファ内の文字列や `vector` をその場で延長せず、再構築のたびに新しい `flatbuffers::FlatBufferBuilder` を構築します。

1. `find_missing_required()` で、`present` なテーブル配下に欠落した `(required)` フィールド（`deprecated` を除く）が無いか確認し、欠落があれば `ImFbErrorCode_RequiredField` を返します。
2. `SizeEstimator` で FlatBuffers のサイズ上限（全体 2 GiB、単一テーブルのインライン 64 KiB）と verifier のテーブル数上限（1,000,000 テーブル）内に収まるか事前確認します（超過時は `ImFbErrorCode_OutOfRange`）。
3. `FlatBufferBuilder::ForceDefaults(true)` を有効にし、ボトムアップでシリアライズします。
   * 先に子要素（`string`、入れ子 `table`、`vector`）を書き出してオフセットを得る。
   * テーブル内ではアライメント幅の大きい順にフィールドを並べ、`present` なフィールドだけを書き込む。`absent` なフィールドは書かない。
   * **`deprecated` フィールドの扱い:** API・UI からは編集不可（`ImFbErrorCode_ReadOnly`）ですが、再構築では **`present` な `deprecated` フィールドの値を変えずにそのまま写し、`absent` な `deprecated` フィールドは書きません**。
   * これにより、`absent` なフィールドと、`present` かつ既定値に等しいスカラー・optional スカラーの明示値・空文字列・長さ 0 の `vector`・空 `table` が往復後も区別されます。
4. スキーマに 4 バイト `file_identifier` があれば渡し、`SizePrefixed` に応じて `Finish` または `FinishSizePrefixed` で新しいバイト列を確定します。

```mermaid
flowchart LR
  BFBS[".bfbs バイナリスキーマ"] --> Model["VerifySchemaBuffer -> SchemaModel"]
  Buf["入力データバッファ"] --> Verify["TableWalker + Verify / VerifySizePrefixed"]
  Model --> Verify
  Verify --> Tree["Document (Node ツリー / present 管理)"]
  Tree --> UI["Draw(Document&) -> Dear ImGui"]
  UI --> Tree
  Tree --> Rebuild["Fresh FlatBufferBuilder (ForceDefaults)"]
  Model --> Rebuild
  Rebuild --> OutBuf["新しい FlatBuffer"]
```

### 4. 型範囲・Dear ImGui ウィジェット対応・テスト

#### 4.1 実装済みの型とウィジェット（`src/editor.cpp`）

`Draw(Document&)` はツリー走査中にウィジェットを描画しつつ編集操作をキューへ集め、走査完了後に `Document` の公開 setter 経由で適用します。

| 分類 | 対象 | 実装した Dear ImGui 対応 |
| :--- | :--- | :--- |
| 論理値 | `bool` | `ImGui::Checkbox` |
| 整数 | `byte` / `ubyte`、`short` / `ushort`、`int` / `uint`、`long` / `ulong` | `ImGui::InputScalar`（`ImGuiDataType_S8`〜`S64` / `U8`〜`U64`） |
| 浮動小数点 | `float`、`double` | `ImGui::InputScalar`（`ImGuiDataType_Float` / `Double`） |
| 列挙型 | `enum`（optional `= null` 含む） | `ImGui::BeginCombo` / `Selectable` / `EndCombo` |
| 文字列 | `string` | `misc/cpp/imgui_stdlib.h` の `ImGui::InputText(const char*, std::string*)` |
| 複合型 | `struct`、`table`、入れ子 `table` | `ImGui::TreeNodeEx` / `TreePop` とフィールドパスごとの `PushID` / `PopID` |
| ベクタ | 上記型の `vector` | `TreeNodeEx` 配下に `Add`、`Up`、`Down`、`Remove`。非複合要素の長いベクタは `ImGuiListClipper` を使用 |
| absent / present 制御 | 全フィールド | `absent` 時は `(absent)` と既定値（optional スカラーは `null`）および `Set` を表示。`present` 時は `Clear`（`required` を除く）。`table` / `string` / `vector` は `Set` / `Clear` を両方表示し無効側をディセーブル |
| 非推奨属性 | `deprecated` フィールド | `ImGui::BeginDisabled` / `EndDisabled` で包み、`Set` / `Clear` やベクタ編集ボタンを出さない。コンテナは確認しやすいよう `ImGuiTreeNodeFlags_DefaultOpen` で開く |

#### 4.2 後回し・未対応項目

* `union`、`union` の `vector`、固定長 `array`、64 ビットオフセット / `Vector64`（`ImFbErrorCode_UnsupportedType` で拒否）
* FlexBuffers
* Dear ImGui のドッキング（`IMGUI_ENABLE_DOCKING` 未定義）およびマルチビューポート

#### 4.3 スキーマとテスト網羅（36 ケース）

* [`schemas/demo.fbs`](../schemas/demo.fbs)（`Catalog` / `Item` / `Vec2` / `ItemKind`、`IMFB`）および `schemas/{scalars,notes,settings,unsupported_union}.fbs`。
* `tests/schemas/` に `coverage.fbs`、`legacy.fbs` / `current.fbs`、`optional.fbs`、`union.fbs`、`union_vector.fbs`、`fixed_array.fbs` を置き、`tests/document_tests.cpp` の 36 ケースで往復・無変更 dirty 抑止・`CreateEmpty`+`(required)`・optional スカラー・一時 `Result::Value()` 寿命・境界／異常系・最小ヘッドレス ImGui `Draw()` を検証しています。

### 5. ネイティブ SDL3 サンプルと WebAssembly（Emscripten）

#### 5.1 ネイティブ SDL3 サンプル（`samples/sdl3/`）

* **エントリポイントと描画（`main.cpp`）:** `SDL_MAIN_USE_CALLBACKS` により `SDL_AppInit` / `SDL_AppEvent` / `SDL_AppIterate` / `SDL_AppQuit` で動作し、Dear ImGui `v1.93.1` の `imgui_impl_sdl3` / `imgui_impl_sdlrenderer3` バックエンドを `samples/sdl3/` でのみコンパイルして `SDL_Renderer` へ描画します。
* **起動時データと自動再構築（`app.cpp`, `embed_bfbs.cmake`）:** ビルド時に埋め込んだ `demo.bfbs` から公開 `Document` API で初期 `Catalog` を構築します。毎フレーム `IsDirty()` なら `RebuildAndCommit()` を実行し、保存前は `Rebuild()` で `(required)` 欠落をガードします。
* **非同期ファイルダイアログと再入防止（`file_dialogs.cpp`, `main.cpp`）:** `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` コールバックは `mutex` 保護の `Inbox` に文字列だけを受け渡し、I/O と `Document` 操作はメインスレッドで行います。macOS AppKit シートによるネスト再入を防ぐため、`SDL_RenderPresent()` 後に遅延表示し `IterateGuard` で再入を無視します。

#### 5.2 WebAssembly（Emscripten シングルスレッド）と GitHub Pages 配信

* `nix develop .#web`（Emscripten `6.0.9`）でネイティブと同じ `cmake/imfb_dependencies.cmake` の固定コミットを用いてビルドし、`SDL_PTHREADS=OFF` の**シングルスレッド WebAssembly**（COOP/COEP 不要）を生成します。
* `samples/sdl3/shell.html` を使い、`index.html`、`index.js`、`index.wasm`、`index.data`（5 スキーマを `/schemas/` にプリロード）、および `samples/sdl3/collect_licenses.cmake` が自動生成する `THIRD_PARTY_LICENSES.txt` を出力します。
* `<input type="file">` 経由で `MEMFS` へ読み込み（元ファイル名保持、16 MiB の誤選択上限ガード、再クリック時の旧要求破棄による固着防止）、保存は `SDL_SaveFile` → `FS.readFile` → Blob ダウンロードで行います。
* 統合 CI（[`.github/workflows/ci.yml`](../.github/workflows/ci.yml)）で Linux `debug`/`sanitize`/`release`、`Web`（5 成果物・ライセンス 9 見出し・リンク・`wasm-opt` 検査）、`gitleaks` が全成功した場合にのみ、`main` から `https://remyroez.github.io/imflatbuffers/` へデプロイされます。

### 6. 依存固定・ビルド規約・ライセンス境界

* **自作コード:** [MIT License](../LICENSE)。
* **コミット SHA 固定の `FetchContent`（`cmake/imfb_dependencies.cmake`、`GIT_SHALLOW` なし、vendoring なし、上流 LICENSE 保持）:**
  * FlatBuffers `v25.12.19`（`7e163021e59cca4f8e1e35a7c828b5c6b7915953`、Apache-2.0、`FLATBUFFERS_LIBCXX_WITH_CLANG=OFF`）
  * Dear ImGui `v1.93.1`（`1ddd7ee13d12cf2663ca175141e38398fab39711`、MIT、静的ライブラリ `imfb_imgui`、`IMGUI_ENABLE_DOCKING` 未定義）
  * SDL `release-3.4.22`（`4efb4a0d95e8187a77f2574d197e6843e483c5bf`、zlib＋同梱 `yuv2rgb` BSD 3-Clause、`IMFB_BUILD_SAMPLE=ON` 時のみ、`SDL_STATIC=ON`、`SDL_DIALOG=ON`）
* **ツール検証と警告・サニタイザ:**
  * configure 時に `flatc --version` に `25.12.19` が含まれなければ `FATAL_ERROR`。
  * `-Wall -Wextra -Wpedantic` と `-Werror` は自作ターゲット（`imflatbuffers`, `imfb_tests`, `imfb_sample`）にのみ適用し、サンプル内の上流 ImGui バックエンド 2 ファイルは `-w` とします。
  * `IMFB_ENABLE_SANITIZERS=ON` は `-fsanitize=address,undefined -fno-sanitize-recover=all` をコンパイル・リンク双方へ適用します（Emscripten 時は拒否）。

### 7. 既知の制限と検証状況

* **検証済み:**
  * macOS（arm64）: `debug` / `sanitize` / `release`（36/36、`imfb_sample` リンク・ネイティブ対話操作）、Emscripten シングルスレッドビルド・`wasm-opt`・`gitleaks`。
  * Linux（x86_64、GitHub Actions CI）: `debug` / `sanitize` / `release`（36/36、`imfb_sample` リンク）、Emscripten Web ビルド・`THIRD_PARTY_LICENSES.txt` 9 見出し・`wasm-opt`、`gitleaks`、GitHub Pages 公開配信。
  * Web デモ手動検証（2027-01-02、デスクトップ 1 ブラウザ）: Open schema / Open data / キャンセル復帰 / Save data / 無編集再保存 / Save schema / Size-prefixed / `notes.bfbs` 必須ガード / `Licenses` リンク表示。
* **既知の制限・未検証:**
  1. `flatc 25.12.19` では `INT64_MAX` を超える `ulong` 既定値が `.bfbs` の符号付き 64 ビット `default_integer` 制約を受ける。
  2. 現時点では `imflatbuffers` が `imfb_imgui` 1.93.1 を `PUBLIC` 同梱しており、別版 ImGui を持つホストアプリ向けターゲット分離・`install()` は次フェーズ（Later）予定。
  3. 共有文字列・vector の展開サイズ上限は未実装（現段階は開発者・デモ用の信頼済み入力前提。Later 予定）。
  4. Windows ビルド／CI、残りデスクトップブラウザ（Firefox / Safari 等）およびモバイルブラウザでの手動操作は未検証。

---

## English

### 1. Layering and Directory Layout

ImFlatBuffers cleanly separates the **C++20 core library** (`imflatbuffers`, static library, no windowing or OS file dialogs) from the **native / WebAssembly SDL3 sample application** (`imfb_sample`).

| Path | Responsibility | Status & Dependency Boundary |
| :--- | :--- | :--- |
| `include/imflatbuffers.h` | Single public header (`namespace ImFlatBuffers`, ImGui-style naming, C++20) | Implemented; hides FlatBuffers / ImGui / SDL behind PIMPL; no SDL dependency |
| `src/` | `schema_model.cpp`, `codec.cpp`, `document.cpp`, `editor.cpp`, internal headers | Implemented; `STATIC` library `imflatbuffers` (currently `PUBLIC`-links `flatbuffers` and `imfb_imgui`; no SDL dependency) |
| `cmake/imfb_dependencies.cmake` | `flatc 25.12.19` check, macOS Nix `git` workaround, commit-SHA-pinned `FetchContent` | Implemented; reused identically by native and Emscripten builds |
| `tests/` | Hand-written C++20 runner `imfb_tests` (36 cases) and coverage/optional/negative schemas | Implemented; no external test framework (includes minimal headless `Draw()` tests) |
| `samples/sdl3/` | SDL3 main-callback app (`main.cpp`, `app.cpp`, `file_dialogs.cpp`, `shell.html`, `embed_bfbs.cmake`, `collect_licenses.cmake`) | Native and Emscripten implemented (`SDL3::SDL3` + Dear ImGui SDL3 / `SDL_Renderer` backends) |
| `schemas/` | `demo.fbs` (`Catalog` / `Item`, `IMFB`) and extra interactive test schemas | Compiled to `.bfbs` at build time via `flatc --binary --schema` |
| `.github/workflows/ci.yml` | Unified CI (Linux `debug`/`sanitize`/`release`, Web, `gitleaks`, gated Pages deploy) | Active and passing; all actions pinned by commit SHA |
| `SECURITY.md` | Vulnerability reporting policy (GitHub Private Vulnerability Reporting) | Present |
| `docs/decisions.md` / `docs/m1-m3-plan.md` | Current decisions / 2027-01-01 historical archive | `include/imflatbuffers.h` and `docs/decisions.md` are authoritative |

All library, test, and sample targets require standard C++20 (`CMAKE_CXX_EXTENSIONS OFF`).

### 2. Public API Surface

The entire public API lives in the single header [`include/imflatbuffers.h`](../include/imflatbuffers.h) (`namespace ImFlatBuffers`):

* **Version:** `VersionMajor` (`0`), `VersionMinor` (`1`), `VersionPatch` (`0`), `VersionString()` (`"0.1.0"`).
* **Errors & results:** `ImFbErrorCode` (`ImFbErrorCode_Ok`, ...), `Error` (`Code`, `Detail`), `Result<T>` / `Result<void>`. Public calls never throw; `Result<T>::Value() &&` returns by value (`T`) so range-for over temporary results is safe; calling `Value()` on a failure prints a diagnostic and aborts.
* **Documents & editing:** `LoadOptions` (`SizePrefixed = false`, `CheckIdentifier = true`), `Buffer`, `ImFbPresence`, `ImFbFieldKind`, `FieldView`, `DrawResult` (`Edited`), and move-only PIMPL `Document`.
  * Entry points: `Document::Load` and `Document::CreateEmpty`.
  * Paths join names with `.` and decimal `[n]` (`items[0].position.x`); `Fields("")` lists root table fields in declaration order.
  * Failed operations leave `Document` unchanged; no-op successful mutations (`Clear` absent, `SetPresent` present, same-bytes scalar/string setters, same-length `VectorResize`, same-index `VectorSwap`) do not set `IsDirty()` (while preserving an existing dirty flag).
  * `Rebuild()` leaves the baseline and `IsDirty()` intact; `RebuildAndCommit()` updates the baseline and clears `dirty` only on success; `Revert()` restores the last baseline.
  * Immediately after `CreateEmpty()`, `BaselineBytes()` cannot be loaded via `Load()` while the root lacks a `(required)` field; callers should save the output of `Rebuild()` / `RebuildAndCommit()`.
  * Absent optional scalars (`= null`) return 0-like values from getters and are distinguished via `Presence()`.
* **UI entry point:** `Result<DrawResult> Draw(Document&)`. Never calls `ImGui::NewFrame`, `Render`, or window `Begin` / `End`; returns `ImFbErrorCode_NoImGuiContext` when no ImGui context is current. `DrawResult::Edited` reports whether an edit was applied successfully (independent of `IsDirty()`).

### 3. Runtime Schema Compilation, Verification, and Reconstruction

1. **Schema compilation (`src/schema_model.cpp`):** Input length is checked before copying. `.bfbs` bytes pass `reflection::VerifySchemaBuffer`, then `compile_schema()` rejects `UType`, `Union`, `Array`, `Vector64`, and `offset64` (`ImFbErrorCode_UnsupportedType`) and validates struct layout/cycles/nesting depth (`64`) and 16-bit vtable limits.
2. **Buffer verification & decoding (`src/codec.cpp`):** Max/min sizes are checked before copying, optional 32-bit size prefix is validated explicitly, `TableWalker` pre-validates table/string/vector offsets and depth (`> 64` -> `DepthExceeded`), then `flatbuffers::Verify` / `VerifySizePrefixed` and `file_identifier` checks run before decoding into an independent in-memory `Node` tree (shared tables expand into independent tree nodes).
3. **Fresh buffer reconstruction (`src/codec.cpp`):** Checks `(required)` fields (`find_missing_required`) and size/table-count bounds (`SizeEstimator`: 2 GiB, 64 KiB inline/table, 1,000,000 tables), then rebuilds bottom-up with a fresh `FlatBufferBuilder` and `ForceDefaults(true)` so absent fields stay omitted while present defaults/optional values/empty strings/empty vectors/empty tables survive round-tripping. `deprecated` fields are read-only (`ImFbErrorCode_ReadOnly`) and copied through unchanged when present (omitted when absent).

### 4. Type Scope, Widgets, and Tests

* **Supported:** `bool`, 8–64-bit signed/unsigned integers, `float`, `double`, `enum`, optional scalars (`= null`), `string`, `struct`, `table`, nested tables (depth <= 64), vectors of those types, defaults, `(required)`, `file_identifier`, explicit 32-bit size prefixes, and read-only `deprecated` copy-through.
* **Deferred / rejected:** `union`, `[union]`, fixed-length `array`, 64-bit offsets / `Vector64` (`ImFbErrorCode_UnsupportedType`), FlexBuffers, Dear ImGui docking, and multi-viewport.
* **Tests (`imfb_tests`, 36 cases):** Self-contained C++20 runner covering round-trips, no-op dirty suppression, `CreateEmpty` with root `(required)` (`schemas/notes.fbs`), optional scalars including enum (`tests/schemas/optional.fbs`), temporary `Result::Value()` range-for lifetime, corrupt/boundary buffers, and minimal headless ImGui `Draw()`.

### 5. Native SDL3 Sample and WebAssembly (Emscripten)

* **Native (`samples/sdl3/`):** SDL3 main callbacks (`SDL_MAIN_USE_CALLBACKS`), `SDL_Renderer` + Dear ImGui SDL3/`SDL_Renderer` backends, embedded `demo.bfbs`, end-of-frame `RebuildAndCommit()`, `Rebuild()` guard before saving data, and main-thread-only async file dialogs with deferred post-present modal presentation + `IterateGuard` re-entrancy protection.
* **WebAssembly (`nix develop .#web`, Emscripten `6.0.9`):** Single-threaded Wasm (`SDL_PTHREADS=OFF`, no COOP/COEP headers) outputting `index.{html,js,wasm,data}` and build-generated `THIRD_PARTY_LICENSES.txt` (linked from `shell.html`). Uses `<input type="file">` -> `MEMFS` (preserving uploaded filenames, re-click picker recovery, and a 16 MiB accidental-upload guard) and `SDL_SaveFile` -> `FS.readFile` -> Blob download. Deployed to `https://remyroez.github.io/imflatbuffers/` only after all jobs in `.github/workflows/ci.yml` succeed on `main`.

### 6. Dependency Pins, Build Rules, and License Boundaries

* **Original code:** [MIT License](../LICENSE).
* **Commit-SHA-pinned `FetchContent` (`cmake/imfb_dependencies.cmake`, no `GIT_SHALLOW`, no vendoring):**
  * FlatBuffers `v25.12.19` (`7e163021e59cca4f8e1e35a7c828b5c6b7915953`, Apache-2.0)
  * Dear ImGui `v1.93.1` (`1ddd7ee13d12cf2663ca175141e38398fab39711`, MIT, non-docking `imfb_imgui` static library)
  * SDL `release-3.4.22` (`4efb4a0d95e8187a77f2574d197e6843e483c5bf`, zlib + bundled `yuv2rgb` BSD 3-Clause, sample only)
* `-Wall -Wextra -Wpedantic` + `-Werror` apply strictly to project targets; `IMFB_ENABLE_SANITIZERS=ON` applies `-fsanitize=address,undefined -fno-sanitize-recover=all` on both compile and link.

### 7. Verification Status and Known Limitations

* **Verified:** macOS arm64 (`debug`/`sanitize`/`release` 36/36, native sample, Web build + `wasm-opt`, `gitleaks`), Linux x86_64 CI (`debug`/`sanitize`/`release` 36/36, Web build + license verification + `wasm-opt`, `gitleaks`, live GitHub Pages), and desktop 1-browser manual Web demo verification (2027-01-02).
* **Limitations & unverified:** `flatc 25.12.19` `ulong` defaults > `INT64_MAX`; bundled `imfb_imgui` 1.93.1 (target split and `install()` deferred to next phase before first release tag); shared-string expansion budget (deferred; current scope assumes trusted developer/demo inputs); Windows builds/CI and remaining desktop/mobile browsers.

---

## 確認した公式資料 / Official References

* **FlatBuffers:** https://flatbuffers.dev/ · [`reflection.fbs`](https://github.com/google/flatbuffers/blob/master/reflection/reflection.fbs) · [`reflection.h`](https://github.com/google/flatbuffers/blob/master/include/flatbuffers/reflection.h) · [`flatbuffer_builder.h`](https://github.com/google/flatbuffers/blob/master/include/flatbuffers/flatbuffer_builder.h)
* **Dear ImGui:** [`imgui.h`](https://github.com/ocornut/imgui/blob/master/imgui.h) · [`imgui_impl_sdl3.h`](https://github.com/ocornut/imgui/blob/master/backends/imgui_impl_sdl3.h) · [`imgui_impl_sdlrenderer3.h`](https://github.com/ocornut/imgui/blob/master/backends/imgui_impl_sdlrenderer3.h) · [`imgui_stdlib.h`](https://github.com/ocornut/imgui/blob/master/misc/cpp/imgui_stdlib.h)
* **SDL3:** [Main Functions](https://wiki.libsdl.org/SDL3/README-main-functions) · [`SDL_Renderer`](https://wiki.libsdl.org/SDL3/CategoryRender) · [`LICENSE.txt`](https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt)
* **Emscripten:** [Filesystem API (`MEMFS`)](https://emscripten.org/docs/api_reference/Filesystem-API.html) · [Pthreads / COOP-COEP](https://emscripten.org/docs/porting/pthreads.html)
