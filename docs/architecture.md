# ImFlatBuffers — アーキテクチャ / Architecture

[日本語](#日本語) | [English](#english) | [確認した公式資料 / Official References](#確認した公式資料--official-references)

> **状態 / Status: 統合ブランチで M1〜M3 実装済み（`0.1.0`、`main` 統合前） / M1–M3 Implemented on Integration Branch (`0.1.0`, pre-`main` integration)**  
> コアライブラリ（`imflatbuffers`）、ホストテスト 26 ケース（`imfb_tests`）、ネイティブ SDL3 サンプル（`imfb_sample`）、および固定タグの `FetchContent` 構成は実装・ビルド検証済みです。`main` へのマージ、`CMakePresets.json` のオプション `ON` 化、および M4（Emscripten / WebAssembly ビルド、ブラウザ `MEMFS` 入出力、CI、GitHub Pages 配信）は未完了・未実装です。  
> The core library (`imflatbuffers`), 26 host tests (`imfb_tests`), native SDL3 sample (`imfb_sample`), and pinned `FetchContent` setup are implemented and build-verified. Merging to `main`, switching `CMakePresets.json` options to `ON`, and M4 (Emscripten / WebAssembly, browser `MEMFS` I/O, CI, and GitHub Pages deployment) remain pending / unimplemented.

---

## 日本語

### 1. レイヤ分離とディレクトリ構成

ImFlatBuffers は、ウィンドウや OS ファイルダイアログを持たない **C++20 コアライブラリ**（`imflatbuffers`、静的ライブラリ）と、SDL3 で描画およびファイル入出力を担う **ネイティブサンプル**（`imfb_sample`）を明確に分離しています。

| パス | 役割 | 実装状況・依存境界 |
| :--- | :--- | :--- |
| `include/imflatbuffers/` | 公開ヘッダ 5 ファイル（名前空間 `imflatbuffers`、C++20） | 実装済み。`document.hpp` は PIMPL で FlatBuffers / ImGui / SDL を隠蔽。`editor.hpp` のみ `<imgui.h>` を include。SDL 非依存 |
| `src/` | `schema_model.cpp`、`codec.cpp`、`document.cpp`、`editor.cpp` と内部ヘッダ | 実装済み。`STATIC` ライブラリ `imflatbuffers`。FlatBuffers と `imfb_imgui` に依存、SDL 非依存 |
| `cmake/imfb_dependencies.cmake` | `flatc 25.12.19` 検証、macOS Nix `git` 回避、`FetchContent` 固定タグ | 実装済み。後の M4（Emscripten）からも同じタグで再利用する設計 |
| `tests/` | 自前 C++20 ランナー `imfb_tests`（26 ケース）と網羅・拒否用スキーマ | 実装済み。`imflatbuffers` と FlatBuffers ヘッダのみ使用（外部テストフレームワークなし） |
| `samples/sdl3/` | SDL3 メインコールバックアプリ（`main.cpp`、`app.cpp`、`file_dialogs.cpp`、`embed_bfbs.cmake`） | ネイティブ版実装済み。`imflatbuffers`、`SDL3::SDL3`、Dear ImGui の SDL3 / `SDL_Renderer` バックエンドを使用。Emscripten 分岐は未実装（M4） |
| `schemas/demo.fbs` | サンプルおよびテスト用の契約スキーマ（`Catalog` / `Item`、`file_identifier "IMFB"`） | ビルド時に `flatc --binary --schema` で `.bfbs` へ変換 |
| `docs/decisions.md` / `docs/m1-m3-plan.md` | 確定事項および M1〜M3 実装契約 | リーダー管理 |

ライブラリ・テスト・サンプルはすべて標準 C++20（`CMAKE_CXX_EXTENSIONS OFF`）でビルドします。

### 2. 公開 API 構成

公開ヘッダは次の 5 ファイルのみです。

* [`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp): `version_major`（`0`）、`version_minor`（`1`）、`version_patch`（`0`）、`version_string()`（`"0.1.0"`）。
* [`include/imflatbuffers/error.hpp`](../include/imflatbuffers/error.hpp): `ErrorCode`（`Ok`, `EmptyInput`, `InvalidSchema`, `InvalidBuffer`, `IdentifierMismatch`, `UnsupportedType`, `UnknownPath`, `TypeMismatch`, `OutOfRange`, `RequiredField`, `ReadOnly`, `DepthExceeded`, `NoImGuiContext`, `Internal`）、`Error`、`Result<T>`、`Result<void>`。公開関数は例外を外へ出さず、失敗時に `Result::value()` を呼ぶと診断出力のうえ `std::abort()` で停止します。
* [`include/imflatbuffers/document.hpp`](../include/imflatbuffers/document.hpp): `LoadOptions`（`size_prefixed = false`, `check_identifier = true`）、`Buffer`、`Presence`（`Absent` / `Present`）、`FieldKind`、`FieldView`、`DrawResult`、およびムーブ専用 PIMPL クラス `Document`。
  * 入口は `Document::load` と `Document::create_empty`。
  * パスは `.` 区切りと 10 進添字 `[n]`（例: `items[0].position.x`）。`fields("")` がルート `table` のフィールド一覧（宣言順）を返します。
  * 失敗した操作は `Document` を変更しません。`rebuild()` は基準バッファと `dirty()` を変えず、`rebuild_and_commit()` は成功時のみ基準バッファを更新して `dirty` を落とします。`revert()` は最後の `load` / `create_empty` / 成功した `rebuild_and_commit` の基準へ戻します。
* [`include/imflatbuffers/editor.hpp`](../include/imflatbuffers/editor.hpp): `Result<DrawResult> draw(Document&)`。`ImGui::NewFrame`、`Render`、ホストウィンドウの `Begin` / `End` は呼ばず、カレント ImGui コンテキストが無ければ `ErrorCode::NoImGuiContext` を返します。
* [`include/imflatbuffers/imflatbuffers.hpp`](../include/imflatbuffers/imflatbuffers.hpp): 上記 4 ヘッダを include するアンブレラヘッダ。

### 3. 実行時スキーマ駆動と編集・再構築モデル

#### 3.1 スキーマ検証と内部モデル構築（`src/schema_model.cpp`）

入力の正は実行時に渡される `.bfbs` とデータバッファであり、未知スキーマを開くために `flatc` 生成 C++ オブジェクト API を前提としません。

1. `.bfbs` を `reflection::VerifySchemaBuffer` で検証し、`reflection::GetSchema` で `reflection::Schema` を取得します。
2. `compile_schema()` が `SchemaModel` へ変換し、`UType` / `Union` / `Array` / `Vector64` / `offset64` を含むスキーマを `ErrorCode::UnsupportedType` で全体拒否します（部分的には開きません）。
3. `struct` のアライメント・サイズ・自己参照・入れ子深度（`max_nesting = 64`）、vtable オフセットの妥当性・16 ビット vtable サイズ上限・重複を検証し、スキーマのフィールド一覧をオフセット順（宣言順）へ並べ替えます。

#### 3.2 データバッファ検証とデコード（`src/codec.cpp`）

1. 最小・最大バッファ長を確認し、`LoadOptions::size_prefixed` が真のときは先頭 32 ビットのサイズ接頭辞が `data.size() - 4` と一致することを検証します（サイズ接頭辞の有無は自動判定しません）。
2. `flatbuffers::Verify` / `flatbuffers::VerifySizePrefixed` を呼ぶ前に独自の `TableWalker` でテーブル・文字列・ベクタの全オフセットを走査します。FlatBuffers `v25.12.19` の `Verify` はフィールドオフセット範囲確認前に読む箇所があり、また `bool` 戻り値だけでは深度超過と破損バッファを区別できないため、`TableWalker` で `DepthExceeded`（64 段超）と `InvalidBuffer` を先に切り分けます。
3. 続けて `flatbuffers::Verify` または `flatbuffers::VerifySizePrefixed` でスキーマ整合性を検証し、`check_identifier` が真かつスキーマに 4 バイト `file_identifier` がある場合は `flatbuffers::BufferHasIdentifier` で確認します（不一致は `IdentifierMismatch`）。
4. 検証済みバッファを `GetAnyRoot` / `GetAnySizePrefixedRoot` で読み取り、各フィールドの `present` 状態を保持するメモリ上の `Node` ツリーへデコードします。

#### 3.3 新規バッファ再構築（`src/codec.cpp`、インプレース延長なし）

既存バッファ内の文字列や `vector` をその場で延長せず、再構築のたびに新しい `flatbuffers::FlatBufferBuilder` を構築します。

1. `find_missing_required()` で、`present` なテーブル配下に欠落した `(required)` フィールド（`deprecated` を除く）が無いか確認し、欠落があれば `ErrorCode::RequiredField` を返します。
2. `SizeEstimator` で FlatBuffers のサイズ上限（全体 2 GiB、単一テーブルのインライン 64 KiB）と verifier のテーブル数上限（1,000,000 テーブル）内に収まるか事前確認し、ビルダー内部の assert や再読込不能バッファの生成を防ぎます（超過時は `ErrorCode::OutOfRange`）。
3. `FlatBufferBuilder::ForceDefaults(true)` を有効にし、ボトムアップでシリアライズします。
   * 先に子要素（`string`、入れ子 `table`、`vector`）を書き出してオフセットを得る。
   * テーブル内ではアライメント幅の大きい順にフィールドを並べ、`present` なフィールドだけを `AddElement` / `AddStructOffset` / `AddOffset` で書き込む。`absent` なフィールドは書かない。
   * **`deprecated` フィールドの扱い:** API・UI からは編集不可（`ReadOnly`）ですが、再構築では **`present` な `deprecated` フィールドの値を変えずにそのまま写し、`absent` な `deprecated` フィールドは書きません**。
   * これにより、`absent` なフィールドと、`present` かつ既定値に等しいスカラー・空文字列・長さ 0 の `vector`・空 `table` が往復後も区別されます。
4. スキーマに 4 バイト `file_identifier` があれば渡し、`size_prefixed` に応じて `Finish` または `FinishSizePrefixed` で新しいバイト列を確定します。

```mermaid
flowchart LR
  BFBS[".bfbs バイナリスキーマ"] --> Model["VerifySchemaBuffer -> SchemaModel"]
  Buf["入力データバッファ"] --> Verify["TableWalker + Verify / VerifySizePrefixed"]
  Model --> Verify
  Verify --> Tree["Document (Node ツリー / present 管理)"]
  Tree --> UI["draw(Document&) -> Dear ImGui"]
  UI --> Tree
  Tree --> Rebuild["Fresh FlatBufferBuilder (ForceDefaults)"]
  Model --> Rebuild
  Rebuild --> OutBuf["新しい FlatBuffer"]
```

### 4. 型範囲と Dear ImGui ウィジェット対応（`src/editor.cpp`）

#### 4.1 実装済みの型とウィジェット

`draw(Document&)` はツリー走査中にウィジェットを描画しつつ編集操作をキューへ集め、走査完了後に `Document` の公開 setter 経由で適用します。

| 分類 | 対象 | 実装した Dear ImGui 対応 |
| :--- | :--- | :--- |
| 論理値 | `bool` | `ImGui::Checkbox` |
| 整数 | `byte` / `ubyte`、`short` / `ushort`、`int` / `uint`、`long` / `ulong` | `ImGui::InputScalar`（`ImGuiDataType_S8`〜`S64` / `U8`〜`U64`） |
| 浮動小数点 | `float`、`double` | `ImGui::InputScalar`（`ImGuiDataType_Float` / `Double`） |
| 列挙型 | `enum` | `ImGui::BeginCombo` / `Selectable` / `EndCombo` |
| 文字列 | `string` | `misc/cpp/imgui_stdlib.h` の `ImGui::InputText(const char*, std::string*)` |
| 複合型 | `struct`、`table`、入れ子 `table` | `ImGui::TreeNodeEx` / `TreePop` とフィールドパスごとの `PushID` / `PopID` |
| ベクタ | 上記型の `vector` | `TreeNodeEx` 配下に `Add`、`Up`、`Down`、`Remove`。非複合要素の長いベクタは `ImGuiListClipper` を使用 |
| absent / present 制御 | 全フィールド | `absent` 時は `(absent)` と既定値テキストを表示し `Set` を出す。`present` 時は `Clear`（`required` を除く）。`table` / `string` / `vector` は `Set` と `Clear` を両方表示し無効側をディセーブル |
| 非推奨属性 | `deprecated` フィールド | `ImGui::BeginDisabled` / `EndDisabled` で包み、`Set` / `Clear` やベクタ編集ボタンを出さない。コンテナは中身を確認できるよう `ImGuiTreeNodeFlags_DefaultOpen` で開く |

#### 4.2 後回し・未対応項目

* `union`、`union` の `vector`、固定長 `array`、64 ビットオフセット / `Vector64`（`UnsupportedType` で拒否）
* FlexBuffers
* Dear ImGui のドッキング（`IMGUI_ENABLE_DOCKING` 未定義）およびマルチビューポート

#### 4.3 スキーマとテスト網羅

* [`schemas/demo.fbs`](../schemas/demo.fbs)（`Catalog` / `Item` / `Vec2` / `ItemKind`、`file_identifier "IMFB"`）はサンプルとテスト共通の契約スキーマです。
* `tests/schemas/` に `coverage.fbs`（`COVR`）、`legacy.fbs` / `current.fbs`（`RECD`、`deprecated` 往復確認）、`union.fbs`、`union_vector.fbs`、`fixed_array.fbs` を置き、`tests/document_tests.cpp` の 26 ケースで往復・境界・異常系（vtable オフセット上限、テーブル数上限、非ルート破損オフセットを含む）を検証しています。

### 5. ネイティブ SDL3 サンプル（実装済み）と WebAssembly 設計（M4・未実装）

#### 5.1 実装済みのネイティブ SDL3 サンプル（`samples/sdl3/`）

* **エントリポイントと描画（`main.cpp`）:** `<SDL3/SDL_main.h>` の前で `SDL_MAIN_USE_CALLBACKS` を定義し、`main()` を書かず `SDL_AppInit`、`SDL_AppEvent`、`SDL_AppIterate`、`SDL_AppQuit` で構成しています。Dear ImGui `v1.93.1` の `backends/imgui_impl_sdl3.cpp` と `backends/imgui_impl_sdlrenderer3.cpp` を `samples/sdl3/` でのみコンパイルし、`SDL_Renderer` へ描画します（`ImGuiConfigFlags_NavEnableKeyboard`、`IniFilename = nullptr`、HiDPI スケール対応、ドッキング・マルチビューポート無効）。
* **起動時データ（`app.cpp`、`embed_bfbs.cmake`）:** ビルド時に `flatc --binary --schema` で生成した `demo.bfbs` を `embed_bfbs.cmake` で C++ ヘッダへ埋め込み、起動時に公開 `Document` API で初期 `Catalog` バッファを構築して `rebuild_and_commit()` します（`title="Demo"`, `revision=1`, 1 件の `Item`、`score` と `children` は `absent`、`position=(0,0)` は `present`、`tags=["demo"]`、`IMFB`、サイズ接頭辞なし）。
* **自動再構築と UI:** 毎フレーム `imflatbuffers::draw(*document_)` の後に `dirty()` なら `rebuild_and_commit()` を呼び、失敗時は基準バイト列を維持したままエラーを表示します。手動の `Rebuild` / `Revert` ボタン、次回読み込み用 `Size-prefixed (next open)` チェックボックス、およびステータス表示（`dirty`、バイト数、サイズ接頭辞有無）を備えます。
* **非同期ファイルダイアログ（`file_dialogs.cpp`）:** `SDL_ShowOpenFileDialog`（`allow_many = false`）と `SDL_ShowSaveFileDialog` を使用し、フィルタはスキーマに `bfbs` / `*`、データに `bin` / `*` を指定します。コールバックは別スレッドから呼ばれ得るため、`mutex` で保護した `Inbox` へパス／エラー文字列を渡すだけとし、`SDL_LoadFile` / `SDL_SaveFile` と `Document` 操作はすべて SDL メインスレッドで実行します。

#### 5.2 M4: Emscripten（WebAssembly）と GitHub Pages 配信（未実装）

> 以下の WebAssembly 機能は M4 向け計画であり、現時点では**未実装・未配信**です（`samples/sdl3/` に Emscripten 分岐は入っていません）。

* `nix develop .#web`（Emscripten）で、`cmake/imfb_dependencies.cmake` の同じ固定タグ（FlatBuffers / Dear ImGui / SDL3）を用いてビルドする設計としています（Nix のネイティブ `sdl3` はリンクしません）。
* 配信予定先の GitHub Pages（予定 URL: `https://remyroez.github.io/imflatbuffers/`、**現在未配信**）は COOP/COEP ヘッダを付与できないため、**シングルスレッド WebAssembly** とします。
* ブラウザでは実ディスク任意パスへの書き込みができないため、Emscripten の `MEMFS`、ブラウザのファイル選択、およびダウンロード書き出しを用いる計画です。

### 6. 依存固定・ビルド規約・ライセンス境界

* **自作コード:** [MIT License](../LICENSE)。
* **FetchContent 固定タグ（`cmake/imfb_dependencies.cmake`、`GIT_SHALLOW TRUE`、vendoring なし、上流 LICENSE 保持）:**
  * FlatBuffers `v25.12.19`（Apache-2.0、`FLATBUFFERS_LIBCXX_WITH_CLANG=OFF`）
  * Dear ImGui `v1.93.1`（MIT、静的ライブラリ `imfb_imgui`、`IMGUI_ENABLE_DOCKING` 未定義）
  * SDL `release-3.4.22`（zlib、`IMFB_BUILD_SAMPLE=ON` 時のみ、`SDL_STATIC=ON`、`SDL_DIALOG=ON`）
* **ツール検証と警告・サニタイザ:**
  * configure 時に `flatc --version` に `25.12.19` が含まれなければ `FATAL_ERROR`。
  * `-Wall -Wextra -Wpedantic` と `IMFB_WARNINGS_AS_ERRORS` の `-Werror` は自作ターゲット（`imflatbuffers`, `imfb_tests`, `imfb_sample`）にのみ適用し、依存へは適用しません（`SYSTEM` インクルードで分離し、`imfb_sample` がコンパイルする上流 ImGui バックエンド 2 ファイルにも `-w` で警告を抑制）。
  * `IMFB_ENABLE_SANITIZERS=ON` は `-fsanitize=address,undefined -fno-sanitize-recover=all`（コンパイル時は `-fno-omit-frame-pointer` を併用）を `flatbuffers`、`imflatbuffers`、`imfb_tests`、`imfb_sample` のコンパイル・リンク双方へ適用します。
  * macOS の Nix シェルでは `/usr/bin/git`（`xcrun` シム）が `DEVELOPER_DIR` の影響で失敗するため、`cmake/imfb_dependencies.cmake` が `DEVELOPER_DIR` を外した `xcode-select -p` から実体の `git` を自動解決します。

### 7. 既知の制限と未検証事項

1. **`flatc 25.12.19` における `INT64_MAX` 超の `ulong` 既定値:** FlatBuffers リフレクションの `default_integer` は符号付き 64 ビット（`int64_t`）であり、`INT64_MAX` を超える `ulong` の既定値は `flatc 25.12.19` での既知の制限です。
2. **macOS Nix シェルの `git` 回避:** Nix シェル外の `xcode-select -p` 経由で `git` を探す回避策に依存するため、Xcode Command Line Tools 側の `git` が無い環境では動作する `GIT_EXECUTABLE` の明示指定が必要です。
3. **GUI 手動操作および実 OS ファイルダイアログ（未検証）:** `imfb_sample` は Debug / ASan+UBSan でのコンパイル・リンクまで検証済みですが、ウィンドウ起動後の手動操作および実ファイルダイアログの読み書きは未検証です。
4. **他 OS・構成・Web（未検証）:** Linux、Windows、`Release` 構成、および M4 の Emscripten / WebAssembly ビルド（`nix develop .#web`）・GitHub Pages 配信は未検証（M4 は未実装）です。

---

## English

### 1. Layering and Directory Layout

ImFlatBuffers cleanly separates the **C++20 core library** (`imflatbuffers`, `STATIC` library, no windowing or OS file dialogs) from the **native SDL3 sample application** (`imfb_sample`).

| Path | Responsibility | Status & Dependency Boundary |
| :--- | :--- | :--- |
| `include/imflatbuffers/` | 5 public headers (`namespace imflatbuffers`, C++20) | Implemented. `document.hpp` hides FlatBuffers / ImGui / SDL behind PIMPL; only `editor.hpp` includes `<imgui.h>`. No SDL dependency |
| `src/` | `schema_model.cpp`, `codec.cpp`, `document.cpp`, `editor.cpp`, internal headers | Implemented. `STATIC` library `imflatbuffers`; links `flatbuffers` and `imfb_imgui`; no SDL dependency |
| `cmake/imfb_dependencies.cmake` | `flatc 25.12.19` check, macOS Nix `git` workaround, pinned `FetchContent` | Implemented; structured for reuse by M4 (Emscripten) with identical tags |
| `tests/` | Hand-written C++20 runner `imfb_tests` (26 cases) and coverage/negative schemas | Implemented. Uses only `imflatbuffers` and FlatBuffers headers (no external test framework) |
| `samples/sdl3/` | SDL3 main-callback app (`main.cpp`, `app.cpp`, `file_dialogs.cpp`, `embed_bfbs.cmake`) | Native sample implemented (`imflatbuffers`, `SDL3::SDL3`, Dear ImGui SDL3 / `SDL_Renderer` backends). No Emscripten branch yet (M4) |
| `schemas/demo.fbs` | Contract schema (`Catalog` / `Item`, `file_identifier "IMFB"`) | Compiled to `.bfbs` at build time via `flatc --binary --schema` |
| `docs/decisions.md` / `docs/m1-m3-plan.md` | Locked decisions and M1–M3 implementation contract | Maintained by project lead |

All library, test, and sample targets require standard C++20 with `CMAKE_CXX_EXTENSIONS` set to `OFF`.

### 2. Public API Surface

The public interface consists solely of five headers:

* [`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp): `version_major` (`0`), `version_minor` (`1`), `version_patch` (`0`), `version_string()` (`"0.1.0"`).
* [`include/imflatbuffers/error.hpp`](../include/imflatbuffers/error.hpp): `ErrorCode` (`Ok`, `EmptyInput`, `InvalidSchema`, `InvalidBuffer`, `IdentifierMismatch`, `UnsupportedType`, `UnknownPath`, `TypeMismatch`, `OutOfRange`, `RequiredField`, `ReadOnly`, `DepthExceeded`, `NoImGuiContext`, `Internal`), `Error`, `Result<T>`, and `Result<void>`. Public calls never throw; calling `value()` on a failure prints a diagnostic and aborts.
* [`include/imflatbuffers/document.hpp`](../include/imflatbuffers/document.hpp): `LoadOptions` (`size_prefixed = false`, `check_identifier = true`), `Buffer`, `Presence` (`Absent` / `Present`), `FieldKind`, `FieldView`, `DrawResult`, and move-only PIMPL `Document`.
  * Entry points: `Document::load` and `Document::create_empty`.
  * Path syntax uses `.` and decimal `[n]` (e.g. `items[0].position.x`); `fields("")` lists root table fields in declaration order.
  * Failed operations leave `Document` unchanged. `rebuild()` preserves the baseline and `dirty()`; `rebuild_and_commit()` replaces the baseline and clears `dirty` only on success; `revert()` restores the last baseline.
* [`include/imflatbuffers/editor.hpp`](../include/imflatbuffers/editor.hpp): `Result<DrawResult> draw(Document&)`. Never calls `ImGui::NewFrame`, `Render`, or window `Begin` / `End`; returns `ErrorCode::NoImGuiContext` when no ImGui context is current.
* [`include/imflatbuffers/imflatbuffers.hpp`](../include/imflatbuffers/imflatbuffers.hpp): Umbrella header including the four headers above.

### 3. Runtime Schema Compilation, Verification, and Reconstruction

#### 3.1 Schema Compilation (`src/schema_model.cpp`)

The authoritative inputs are a runtime `.bfbs` binary schema and data buffer; opening an unknown schema does not require `flatc`-generated C++ object API classes.

1. `.bfbs` bytes are verified with `reflection::VerifySchemaBuffer` and loaded via `reflection::GetSchema`.
2. `compile_schema()` builds an internal `SchemaModel` and rejects any schema containing `UType`, `Union`, `Array`, `Vector64`, or `offset64` fields with `ErrorCode::UnsupportedType` (never partially opened).
3. Struct alignment/size/cycles/nesting depth (`max_nesting = 64`), vtable offsets/overlaps, and the 16-bit vtable size limit are validated, and fields are sorted into declaration order by offset.

#### 3.2 Buffer Verification and Decoding (`src/codec.cpp`)

1. Minimum/maximum buffer sizes are checked, and when `LoadOptions::size_prefixed` is true the leading 32-bit length prefix must equal `data.size() - 4` (never auto-detected).
2. Before calling `flatbuffers::Verify` / `flatbuffers::VerifySizePrefixed`, an internal `TableWalker` checks every table, string, and vector offset because FlatBuffers `v25.12.19` reads a field offset before checking bounds and its `bool` return cannot distinguish depth overflow from corruption. `TableWalker` separates `DepthExceeded` (> 64 levels) from `InvalidBuffer`.
3. `flatbuffers::Verify` / `flatbuffers::VerifySizePrefixed` validates structural schema conformance, and when `check_identifier` is true and the schema declares a 4-byte `file_identifier`, `flatbuffers::BufferHasIdentifier` verifies it (`IdentifierMismatch` on mismatch).
4. Verified data is decoded via `GetAnyRoot` / `GetAnySizePrefixedRoot` into an in-memory `Node` tree that tracks `present` state explicitly.

#### 3.3 Rebuilding via `FlatBufferBuilder` (`src/codec.cpp`, No In-Place Growth)

Strings and vectors are never resized in place. Every rebuild constructs a new buffer using a fresh `flatbuffers::FlatBufferBuilder`:

1. `find_missing_required()` checks that no present table lacks a `(required)` non-`deprecated` field (`ErrorCode::RequiredField`).
2. `SizeEstimator` bounds output size (2 GiB buffer, 64 KiB inline per table) and enforces the verifier's 1,000,000-table limit upfront so `FlatBufferBuilder` cannot abort and every successful rebuild can be loaded back (`ErrorCode::OutOfRange`).
3. Serialization runs bottom-up with `FlatBufferBuilder::ForceDefaults(true)`:
   * Out-of-line children (`string`, nested `table`, `vector`) are serialized first to obtain offsets.
   * Within each table, fields are written widest-alignment first; only `present` fields are emitted (`AddElement`, `AddStructOffset`, `AddOffset`), while `absent` fields are omitted.
   * **`deprecated` fields:** Read-only via API (`ReadOnly`) and UI, and on rebuild **`present` `deprecated` values are copied through unchanged while `absent` `deprecated` fields are omitted**.
   * Present defaults, present empty strings, present 0-length vectors, and present empty tables therefore remain distinct from absent fields after round-tripping.
4. `Finish` or `FinishSizePrefixed` finalizes the buffer with the schema's 4-byte `file_identifier` when present.

### 4. Type Scope and Dear ImGui Mapping (`src/editor.cpp`)

#### 4.1 Implemented Types and Widgets

`draw(Document&)` traverses the `Node` tree, queues edit actions during drawing, and applies them via `Document`'s public setters once traversal finishes.

| Category | Scope | Implemented Dear ImGui Mapping |
| :--- | :--- | :--- |
| Boolean | `bool` | `ImGui::Checkbox` |
| Integers | `byte` / `ubyte`, `short` / `ushort`, `int` / `uint`, `long` / `ulong` | `ImGui::InputScalar` (`ImGuiDataType_S8`..`S64` / `U8`..`U64`) |
| Floating-point | `float`, `double` | `ImGui::InputScalar` (`ImGuiDataType_Float` / `Double`) |
| Enumerations | `enum` | `ImGui::BeginCombo` / `Selectable` / `EndCombo` |
| Strings | `string` | `ImGui::InputText(const char*, std::string*)` from `misc/cpp/imgui_stdlib.h` |
| Composites | `struct`, `table`, nested `table` | `ImGui::TreeNodeEx` / `TreePop` scoped by field path via `PushID` / `PopID` |
| Vectors | `vector` of the above types | `TreeNodeEx` with `Add`, `Up`, `Down`, `Remove`; `ImGuiListClipper` for non-composite vectors |
| Presence controls | All fields | Absent fields show `(absent)` + default text and `Set`; present fields show `Clear` (except `required`). `table`, `string`, and `vector` show both `Set` and `Clear` with the no-op button disabled |
| Deprecated fields | `deprecated` fields | Wrapped in `ImGui::BeginDisabled` / `EndDisabled` with no `Set` / `Clear` or vector edit buttons; containers default open (`ImGuiTreeNodeFlags_DefaultOpen`) for inspection |

#### 4.2 Deferred / Unsupported Items

* `union`, vectors of `union`, fixed-length `array`, 64-bit offsets / `Vector64` (rejected with `UnsupportedType`)
* FlexBuffers
* Dear ImGui docking (`IMGUI_ENABLE_DOCKING` not defined) and multi-viewport

#### 4.3 Contract and Test Schemas

* [`schemas/demo.fbs`](../schemas/demo.fbs) (`Catalog` / `Item` / `Vec2` / `ItemKind`, `file_identifier "IMFB"`) is shared between sample and tests.
* `tests/schemas/` provides `coverage.fbs` (`COVR`), `legacy.fbs` / `current.fbs` (`RECD`, deprecated round-trip), `union.fbs`, `union_vector.fbs`, and `fixed_array.fbs`, exercised by 26 cases in `tests/document_tests.cpp` (including vtable offset limit, table count limit, and non-root bad offsets).

### 5. Native SDL3 Sample (Implemented) and WebAssembly Design (M4 — Not Implemented Yet)

#### 5.1 Implemented Native SDL3 Sample (`samples/sdl3/`)

* **Callbacks & rendering (`main.cpp`):** Defines `SDL_MAIN_USE_CALLBACKS` before `<SDL3/SDL_main.h>` and implements `SDL_AppInit`, `SDL_AppEvent`, `SDL_AppIterate`, and `SDL_AppQuit` (no `main()`). Compiles Dear ImGui `v1.93.1` `backends/imgui_impl_sdl3.cpp` and `backends/imgui_impl_sdlrenderer3.cpp` solely in `samples/sdl3/` and renders through `SDL_Renderer` (`ImGuiConfigFlags_NavEnableKeyboard`, `IniFilename = nullptr`, HiDPI scaling, no docking or multi-viewport).
* **Startup document (`app.cpp`, `embed_bfbs.cmake`):** Compiles `schemas/demo.fbs` via `flatc --binary --schema` and embeds `demo.bfbs` into a generated header so the binary does not depend on working directory. At startup, builds the initial `Catalog` document via public `Document` APIs and commits it (`title="Demo"`, `revision=1`, one `Item` with `score` and `children` absent, `position=(0,0)` present, `tags=["demo"]`, `IMFB`, non-size-prefixed).
* **End-of-frame rebuild & UI:** Calls `rebuild_and_commit()` at the end of any frame where `document_->dirty()` is true; keeps baseline bytes and shows the error on failure. Exposes `Rebuild`, `Revert`, `Size-prefixed (next open)`, and status (`dirty`, byte count, size-prefix flag).
* **Asynchronous file dialogs (`file_dialogs.cpp`):** Uses `SDL_ShowOpenFileDialog` (`allow_many = false`) and `SDL_ShowSaveFileDialog` with `bfbs`/`*` (schema) and `bin`/`*` (data) filters. Callbacks only store path/error strings in a mutex-protected `Inbox`; all `SDL_LoadFile` / `SDL_SaveFile` and `Document` calls stay strictly on the SDL main thread.

#### 5.2 M4: Emscripten (WebAssembly) and GitHub Pages Deployment (Not Implemented Yet)

> WebAssembly support is **planned for M4 and not implemented or deployed yet** (`samples/sdl3/` currently contains no Emscripten branch).

* Planned to build under `nix develop .#web` reusing `cmake/imfb_dependencies.cmake` with the same FlatBuffers / Dear ImGui / SDL3 tags (never linking Nix's native `sdl3`).
* Single-threaded WebAssembly is required because GitHub Pages (planned URL: `https://remyroez.github.io/imflatbuffers/`, **not live yet**) cannot serve COOP/COEP headers for `SharedArrayBuffer`.
* Browser file I/O will use Emscripten `MEMFS`, browser file selection, and browser download export.

### 6. Dependency Pins, Build Gates, and License Boundaries

* **Original code:** [MIT License](../LICENSE).
* **Pinned `FetchContent` tags (`cmake/imfb_dependencies.cmake`, `GIT_SHALLOW TRUE`, never vendored, upstream LICENSE files preserved):**
  * FlatBuffers `v25.12.19` (Apache-2.0, `FLATBUFFERS_LIBCXX_WITH_CLANG=OFF`)
  * Dear ImGui `v1.93.1` (MIT, built as static `imfb_imgui`, no `IMGUI_ENABLE_DOCKING`)
  * SDL `release-3.4.22` (zlib, fetched only when `IMFB_BUILD_SAMPLE=ON`, `SDL_STATIC=ON`, `SDL_DIALOG=ON`)
* **Tooling, warnings, and sanitizers:**
  * Configure fails with `FATAL_ERROR` unless `flatc --version` contains `25.12.19`.
  * `-Wall -Wextra -Wpedantic` and `-Werror` (`IMFB_WARNINGS_AS_ERRORS=ON`) apply only to project targets (`imflatbuffers`, `imfb_tests`, `imfb_sample`), while dependencies use `SYSTEM` includes (and the two upstream ImGui backend `.cpp` files compiled into `imfb_sample` use `-w`).
  * `IMFB_ENABLE_SANITIZERS=ON` applies `-fsanitize=address,undefined -fno-sanitize-recover=all` (plus `-fno-omit-frame-pointer` on compile) to both compile and link flags of `flatbuffers`, `imflatbuffers`, `imfb_tests`, and `imfb_sample`.
  * On macOS under `nix develop`, `cmake/imfb_dependencies.cmake` works around the `/usr/bin/git` `xcrun` shim failing under Nix's `DEVELOPER_DIR` by resolving `git` via `xcode-select -p` (with `DEVELOPER_DIR` unset).

### 7. Known Limitations and Unverified Items

1. **`ulong` defaults > `INT64_MAX` (`flatc 25.12.19`):** FlatBuffers reflection stores `default_integer` as signed 64-bit (`int64_t`), making `ulong` schema defaults above `INT64_MAX` a known limitation with `flatc 25.12.19`.
2. **macOS Nix shell `git` workaround:** Relies on `xcode-select -p` locating a working `git` outside Nix's `DEVELOPER_DIR`; environments without Xcode Command Line Tools' `git` must supply a working `GIT_EXECUTABLE`.
3. **Interactive GUI and real OS file dialogs (Unverified):** `imfb_sample` is verified through Debug and ASan+UBSan compilation and linking only; interactive GUI usage and real OS open/save dialogs have not been manually verified.
4. **Other platforms, Release, and Web (Unverified):** Linux, Windows, `Release` builds, and M4 Emscripten / WebAssembly (`nix develop .#web`) / GitHub Pages deployment are unverified (and M4 is not implemented yet).

---

## 確認した公式資料 / Official References

* **FlatBuffers**
  * Documentation Portal: https://flatbuffers.dev/
  * Reflection Meta-Schema (`reflection/reflection.fbs`): https://github.com/google/flatbuffers/blob/master/reflection/reflection.fbs
  * C++ Reflection Header (`include/flatbuffers/reflection.h`): https://github.com/google/flatbuffers/blob/master/include/flatbuffers/reflection.h
  * C++ Reflection Implementation (`src/reflection.cpp`): https://github.com/google/flatbuffers/blob/master/src/reflection.cpp
  * C++ `FlatBufferBuilder` Header (`include/flatbuffers/flatbuffer_builder.h`): https://github.com/google/flatbuffers/blob/master/include/flatbuffers/flatbuffer_builder.h
* **Dear ImGui**
  * Core Public API (`imgui.h`): https://github.com/ocornut/imgui/blob/master/imgui.h
  * SDL3 Platform Backend (`backends/imgui_impl_sdl3.h`): https://github.com/ocornut/imgui/blob/master/backends/imgui_impl_sdl3.h
  * SDL3 `SDL_Renderer` Backend (`backends/imgui_impl_sdlrenderer3.h`): https://github.com/ocornut/imgui/blob/master/backends/imgui_impl_sdlrenderer3.h
  * C++ `std::string` Input Wrapper (`misc/cpp/imgui_stdlib.h`): https://github.com/ocornut/imgui/blob/master/misc/cpp/imgui_stdlib.h
* **SDL3**
  * Main Functions & `SDL_MAIN_USE_CALLBACKS` Guide: https://wiki.libsdl.org/SDL3/README-main-functions
  * `SDL_AppInit`: https://wiki.libsdl.org/SDL3/SDL_AppInit
  * `SDL_AppIterate`: https://wiki.libsdl.org/SDL3/SDL_AppIterate
  * `SDL_AppEvent`: https://wiki.libsdl.org/SDL3/SDL_AppEvent
  * `SDL_AppQuit`: https://wiki.libsdl.org/SDL3/SDL_AppQuit
  * 2D Accelerated Rendering (`SDL_Renderer`): https://wiki.libsdl.org/SDL3/CategoryRender
  * SDL License (`LICENSE.txt`, zlib): https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt
* **Emscripten**
  * File System API (`MEMFS`): https://emscripten.org/docs/api_reference/Filesystem-API.html
  * Pthreads Support (`SharedArrayBuffer` and COOP/COEP requirements): https://emscripten.org/docs/porting/pthreads.html
