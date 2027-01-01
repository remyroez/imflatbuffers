# ImFlatBuffers — アーキテクチャ / Architecture

[日本語](#日本語) | [English](#english) | [確認した公式資料 / Official References](#確認した公式資料--official-references)

> **状態 / Status: 準備ツリー (`0.1.0`) / Preparation Tree (`0.1.0`)**  
> 現在このリポジトリにあるのは準備ツリー（[`CMakeLists.txt`](../CMakeLists.txt) の C++20 `INTERFACE` ターゲット、[`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp) のバージョン文字列、契約スキーマ [`schemas/demo.fbs`](../schemas/demo.fbs)、[`flake.nix`](../flake.nix)、[`docs/decisions.md`](./decisions.md)）のみです。  
> Dear ImGui による編集 UI、リフレクション走査とバッファ再構築、テスト、SDL3 サンプル、Emscripten ビルド、GitHub Pages への配信はいずれも**未実装**です。以下の設計は [`docs/decisions.md`](./decisions.md) で固定された方針を記述しています。  
> This repository currently contains only the preparation tree. The Dear ImGui editor UI, reflection traversal, buffer reconstruction, tests, SDL3 sample, Emscripten build, and GitHub Pages deployment are **not implemented yet**. The sections below describe the target design locked in [`docs/decisions.md`](./decisions.md).

---

## 日本語

### 1. 現在の実装範囲と設計の位置づけ

バージョン `0.1.0` の準備ツリーで実際にコンパイル・公開されている C++ 要素は、[`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp) の `imflatbuffers::version_major`、`imflatbuffers::version_minor`、`imflatbuffers::version_patch`、および `imflatbuffers::version_string()` のみです。`src/` と `tests/` にはプレースホルダしかなく、`IMFB_BUILD_TESTS` と `IMFB_BUILD_SAMPLE` を `ON` にすると CMake が `FATAL_ERROR` で停止します。

本書では、未実装の内部クラス名や公開関数シグネチャを仮定して既成事実化することはせず、[`docs/decisions.md`](./decisions.md) で確定した責務境界・データフロー・外部 API との接続点を定義します。

### 2. レイヤ分離とディレクトリ構成

ImFlatBuffers は、ウィンドウやプラットフォーム入出力を持たない**コアライブラリ**と、SDL3 を用いて画面描画とファイル入出力を担う**サンプルアプリケーション**を明確に分離します。

| パス | 役割 | 依存境界 |
| :--- | :--- | :--- |
| `include/imflatbuffers/` | 公開ヘッダ（名前空間 `imflatbuffers`、C++20） | FlatBuffers、Dear ImGui（SDL 非依存） |
| `src/` | リフレクション走査・編集状態・バッファ再構築・ImGui UI 実装 | FlatBuffers、Dear ImGui（SDL 非依存） |
| `samples/sdl3/` | ウィンドウ、イベントループ、描画バックエンド、ファイル入出力 | `imflatbuffers`、SDL3、Dear ImGui バックエンド、Emscripten（Web 時） |
| `schemas/demo.fbs` | サンプルおよび検証用の契約スキーマ（`file_identifier "IMFB"`） | ビルド時に `flatc --binary --schema` で `.bfbs` へ変換 |
| `tests/` | ホスト上のラウンドトリップ・境界テスト | `imflatbuffers`、FlatBuffers |
| `docs/decisions.md` | リーダーが管理する確定事項の正 | 変更時はリーダー判断を要する |

言語規格はライブラリ・サンプルともに C++20 とし、`CMAKE_CXX_EXTENSIONS` は `OFF` に固定します。

### 3. 実行時スキーマ駆動と編集・再構築モデル

#### 3.1 入力の正（`.bfbs` とデータバッファ）

ライブラリが受け取るスキーマの正は、実行時に与えられるバイナリスキーマ（`.bfbs`）とデータバッファです。`flatc` が生成する特定のスキーマ向け C++ オブジェクト API（`--gen-object-api` 等）を未知スキーマの読み込み前提にはしません。これにより、アプリケーションやライブラリを再コンパイルすることなく任意の `.bfbs` と対応バッファを開けます。

FlatBuffers 公式の `flatbuffers/reflection.h` および `flatbuffers/reflection_generated.h`（メタスキーマ `reflection/reflection.fbs` から生成）に基づき、入力検証と走査には次の仕組みを用います。

1. **バイナリスキーマの検証と取得:** `.bfbs` バッファを `reflection::VerifySchemaBuffer` で検証し、`reflection::GetSchema` で `reflection::Schema`（`root_table()`、`objects()`、`enums()`、`file_ident()` 等）を取得します。
2. **データバッファの識別子・サイズ接頭辞・構造検証:**
   * サイズ接頭辞（size prefix）の有無を呼び出し側または設定で区別し、必要に応じて `flatbuffers::BufferHasIdentifier` で 4 バイトの `file_identifier` を確認します。
   * データバッファの境界とオフセット整合性を `flatbuffers::Verify`（通常バッファ）または `flatbuffers::VerifySizePrefixed`（サイズ接頭辞付きバッファ）で `reflection::Schema` とルート `reflection::Object` に対して検証します。
3. **動的ルート取得と走査:** `flatbuffers::GetAnyRoot` または `flatbuffers::GetAnySizePrefixedRoot` で型なしルート `flatbuffers::Table` を取得し、`reflection::Object`・`reflection::Field`・`reflection::Type`（`reflection::BaseType`）・`reflection::Enum`（`reflection::EnumVal`）を辿ってフィールド値と `flatbuffers::Struct` / 入れ子 `flatbuffers::Table` / ベクタを読み取ります。

#### 3.2 新規バッファ再構築（インプレース延長の不採用）

FlatBuffers のバイナリ形式では、可変長要素（`string` や `vector`、フィールド追加を伴う `table`）のサイズを既存バッファ内で安全にその場延長（インプレース拡張）できません。そのため ImFlatBuffers はインプレース延長を行わず、編集結果を `flatbuffers::FlatBufferBuilder`（`flatbuffers/flatbuffer_builder.h`）へシリアライズして**新しい FlatBuffer を構築する**方式に固定しています。

再構築の基本順序は FlatBuffers のボトムアップ規則に従います。

1. 子要素（`CreateString` による文字列、入れ子 `table`、`CreateVector` 等によるベクタ）を先にシリアライズしてオフセットを得る。
2. `StartTable` と `EndTable` の間で、各非 `deprecated` フィールドの vtable スロットに対しスカラー値（`AddElement`、デフォルト値との比較を含む）、インライン `struct`（`AddStruct`）、または参照オフセット（`AddOffset`）を記録する。
3. ルート `table` のオフセットと必要に応じた `file_identifier` を渡し、サイズ接頭辞なしの場合は `Finish`、サイズ接頭辞ありの場合は `FinishSizePrefixed` でバッファを確定する。

```mermaid
flowchart LR
  BFBS[".bfbs バイナリスキーマ"] --> Schema["reflection::GetSchema"]
  Buf["入力データバッファ"] --> Verify["flatbuffers::Verify / VerifySizePrefixed"]
  Schema --> Verify
  Verify --> Traverse["リフレクション走査・編集状態"]
  Traverse --> UI["Dear ImGui ウィジェット描画・編集"]
  UI --> Traverse
  Traverse --> Rebuild["flatbuffers::FlatBufferBuilder で再構築"]
  Schema --> Rebuild
  Rebuild --> OutBuf["新しい FlatBuffer"]
```

### 4. 初期バージョンの型範囲と Dear ImGui 対応方針

#### 4.1 扱う型と属性

| 分類 | 初期バージョンの対象 | Dear ImGui ウィジェット対応方針 |
| :--- | :--- | :--- |
| 論理値 | `bool` | `ImGui::Checkbox` |
| 整数 | 8〜64 ビット符号付き・符号なし整数（`byte` / `ubyte`、`short` / `ushort`、`int` / `uint`、`long` / `ulong`） | `ImGui::InputScalar`（対応する `ImGuiDataType_` を指定） |
| 浮動小数点 | `float`、`double` | `ImGui::InputScalar` |
| 列挙型 | `enum`（`reflection::Enum` / `reflection::EnumVal`） | `ImGui::BeginCombo` / `ImGui::EndCombo` |
| 文字列 | `string` | `ImGui::InputText`（`misc/cpp/imgui_stdlib.h` の利用有無は実装時に確定） |
| 複合型 | `struct`、`table`、`table` の入れ子 | `ImGui::TreeNodeEx` / `ImGui::TreePop` と `ImGui::PushID` / `ImGui::PopID` による階層展開 |
| ベクタ | 上記対象型の `vector` | 要素ごとの ID スコープ分離と要素追加・削除・並べ替えを伴う再構築 |
| バッファ仕様 | デフォルト値、`file_identifier`、サイズ接頭辞（size prefix）の有無 | スキーマ定義と入力設定に従い読み取り・再構築時に保持 |
| 非推奨属性 | `deprecated` フィールド | 表示するが、`ImGui::BeginDisabled` / `ImGui::EndDisabled` で編集不可（読み取り専用）にする |

#### 4.2 後回し項目（初期バージョン対象外）

[`docs/decisions.md`](./decisions.md) により、以下は初期バージョンの対象外（後回し）とします。

* `union` および `union` の `vector`
* FlexBuffers
* Dear ImGui のドッキング（docking）
* Dear ImGui のマルチビューポート（multi-viewport）

#### 4.3 契約スキーマ（`schemas/demo.fbs`）

[`schemas/demo.fbs`](../schemas/demo.fbs) は、ゲーム固有の世界設定を持ち込まずに `union` を除く初期対応経路をサンプルで検証するための契約データです。

* `namespace imfb.demo;`、`root_type Catalog;`、`file_identifier "IMFB";`
* `enum ItemKind : ubyte`（`None`, `Tool`, `Note`, `Group`）
* `struct Vec2`（`x: float`, `y: float`）
* `table Item`（`id: uint`, `name: string`, `kind: ItemKind = None`, `enabled: bool = true`, `quantity: int = 1`, `score: float`, `position: Vec2`, `tags: [string]`, `children: [Item]`）
* `table Catalog`（`title: string`, `revision: uint = 0`, `items: [Item]`）

これにより、スカラー、明示デフォルト値、`enum`、`string`、インライン `struct`、文字列ベクタ、`table` ベクタ、自己参照による `table` の入れ子、およびファイル識別子 `IMFB` を一貫して確認できます。`demo.fbs` に現れない整数幅（8 / 16 / 64 ビット）や `double`、`deprecated` 属性、サイズ接頭辞付きバッファは `tests/` のラウンドトリップテストで網羅します。

### 5. SDL3 サンプルと WebAssembly（Emscripten）設計

#### 5.1 SDL3 メインコールバックと描画構成

`samples/sdl3/` は `<SDL3/SDL_main.h>` の前で `SDL_MAIN_USE_CALLBACKS` を定義し、`main()` を書かずに次の 4 コールバックでライフサイクルを構成します。

* `SDL_AppInit`: `SDL_Init`、`SDL_Window` と `SDL_Renderer` の生成（`SDL_CreateWindowAndRenderer` 等）、`ImGui::CreateContext`、および SDL3 / `SDL_Renderer` バックエンドの初期化を行い、`SDL_AppResult`（`SDL_APP_CONTINUE` / `SDL_APP_FAILURE`）を返す。
* `SDL_AppEvent`: 入力・終了イベントを受け取り、Dear ImGui の SDL3 バックエンド（`ImGui_ImplSDL3_ProcessEvent`）へ渡す。
* `SDL_AppIterate`: 1 フレーム分の ImGui フレーム開始（`ImGui_ImplSDLRenderer3_NewFrame`、`ImGui_ImplSDL3_NewFrame`、`ImGui::NewFrame`）、エディタ UI 構築、`ImGui::Render`、`SDL_RenderClear`、`ImGui_ImplSDLRenderer3_RenderDrawData`、`SDL_RenderPresent` を実行する。ブロックする無限ループを持たないため、ネイティブと Emscripten の双方で同一構造のまま動作します。
* `SDL_AppQuit`: Dear ImGui バックエンド（`ImGui_ImplSDLRenderer3_Shutdown`、`ImGui_ImplSDL3_Shutdown`）とコンテキスト（`ImGui::DestroyContext`）、SDL リソースを解放する。

#### 5.2 ネイティブとブラウザのファイル入出力境界

* **ネイティブビルド:** OS のファイルパスを指定して `.bfbs` とデータバッファを読み込み、再構築したバッファを指定パスへ書き出します。
* **Web（Emscripten）ビルド:** ブラウザのサンドボックスからは実ディスクの任意パスへ直接書き込めません。ファイルは Emscripten のメモリ上の仮想ファイルシステム（`MEMFS`）上に配置し、ブラウザのファイル選択で `.bfbs` とデータバッファを取り込み、再構築後のバッファはブラウザのダウンロード機能で保存します。

#### 5.3 シングルスレッド WebAssembly と依存取得方針

* **シングルスレッド構成:** Emscripten のスレッド機能（`-pthread`）はブラウザ上で `SharedArrayBuffer` を必要とし、配信サーバによる `Cross-Origin-Opener-Policy: same-origin` および `Cross-Origin-Embedder-Policy: require-corp`（COOP/COEP）ヘッダが必須になります。配信予定先の GitHub Pages（予定 URL: `https://remyroez.github.io/imflatbuffers/`、**現在未配信**）では任意の COOP/COEP ヘッダを付与できないため、WebAssembly ビルドはシングルスレッドとします。
* **ツールチェーンと依存の一致:** ネイティブ環境は `nix develop`、Web 向け環境は `nix develop .#web`（Emscripten）で提供します。実装時は CMake 側でホスト用と WebAssembly 用の SDL3・Dear ImGui・FlatBuffers ランタイムが同じバージョンになるよう取得し、Nix のネイティブ用 `sdl3` パッケージを WebAssembly ターゲットへ誤ってリンクしない構成にします。

### 6. ライセンス境界

* 本リポジトリの自作コードは **MIT License**（[`LICENSE`](../LICENSE)）です。
* 外部依存はそれぞれの上流ライセンスを維持したまま分離します。
  * **FlatBuffers:** Apache-2.0
  * **Dear ImGui:** MIT
  * **SDL (SDL3):** zlib
* 準備コミットでは依存ソースをリポジトリ内に同梱（vendoring）していません。依存取得を導入する際も、上流の著作権表示やライセンスファイルを削除したり、MIT へ再許諾したりしません。

### 7. 未確認の点

現時点（準備ツリー `0.1.0`）では以下の挙動が**未確認**であり、各実装マイルストーンで検証します。

1. **Dear ImGui 固定リビジョンでのバックエンド関数シグネチャ（未確認）:** Dear ImGui はまだ CMake でバージョン固定・取得されていません。`backends/imgui_impl_sdl3.h`（`ImGui_ImplSDL3_InitForSDLRenderer` 等）、`backends/imgui_impl_sdlrenderer3.h`（2024 年半ばに `SDL_Renderer*` 引数が追加された `ImGui_ImplSDLRenderer3_RenderDrawData` 等）、および `misc/cpp/imgui_stdlib.h` の最終採用版における正確な関数シグネチャは、実装時に取得する公式ヘッダでの確認が未了（**未確認**）です。
2. **リフレクション再構築のラウンドトリップ詳細（未確認）:** `flatbuffers::FlatBufferBuilder` を用いた動的再構築におけるデフォルト値省略・保持の細部、`deprecated` フィールド混在時のバイナリ再構築結果、サイズ接頭辞や `file_identifier` を伴う異常系バッファの扱いは、コアおよび `tests/` が未実装のため**未確認**です。
3. **CMake 依存取得と Emscripten / GitHub Pages 実機動作（未確認）:** ホストと `nix develop .#web` 間で同一バージョンの依存ランタイムを CMake で取得・ビルドする手順、シングルスレッド WebAssembly 上での `MEMFS` とファイル選択・ダウンロードの連携、および GitHub Pages への配置動作は未実装のため**未確認**です。

---

## English

### 1. Current Implementation Status and Architectural Scope

In the `0.1.0` preparation tree, the only implemented C++ symbols are `imflatbuffers::version_major`, `imflatbuffers::version_minor`, `imflatbuffers::version_patch`, and `imflatbuffers::version_string()` in [`include/imflatbuffers/version.hpp`](../include/imflatbuffers/version.hpp). `src/` and `tests/` currently hold placeholders, and enabling `IMFB_BUILD_TESTS` or `IMFB_BUILD_SAMPLE` triggers a CMake `FATAL_ERROR`.

Rather than inventing speculative public C++ signatures before code exists, this document defines the module boundaries, runtime reflection and buffer-rebuilding model, and verified external API integration points locked in [`docs/decisions.md`](./decisions.md).

### 2. Layering and Directory Layout

ImFlatBuffers separates the **core editing library** (free of windowing and OS file dialogs) from the **SDL3 sample application** (which owns windowing, rendering setup, and platform file I/O).

| Path | Responsibility | Dependency Boundary |
| :--- | :--- | :--- |
| `include/imflatbuffers/` | Public headers (`namespace imflatbuffers`, C++20) | FlatBuffers, Dear ImGui (no SDL dependency) |
| `src/` | Reflection traversal, edit state, buffer rebuild, ImGui widgets | FlatBuffers, Dear ImGui (no SDL dependency) |
| `samples/sdl3/` | Window, callback lifecycle, renderer backend, native/Web file I/O | `imflatbuffers`, SDL3, Dear ImGui backends, Emscripten (on Web) |
| `schemas/demo.fbs` | Contract schema for sample & tests (`file_identifier "IMFB"`) | Compiled to `.bfbs` at build time via `flatc --binary --schema` |
| `tests/` | Host round-trip and boundary verification tests | `imflatbuffers`, FlatBuffers |
| `docs/decisions.md` | Authoritative decision record maintained by the project lead | Changes require lead approval |

Both the library and sample require standard C++20 with `CMAKE_CXX_EXTENSIONS` set to `OFF`.

### 3. Runtime Schema Input and Reconstruction Model

#### 3.1 Authoritative Inputs (`.bfbs` and Data Buffer)

The library operates directly on a runtime binary schema (`.bfbs`) and a data buffer. It does not rely on `flatc`-generated C++ object API classes to open unknown schemas, so opening a new schema requires no recompilation.

Using FlatBuffers' official reflection headers (`flatbuffers/reflection.h` and `flatbuffers/reflection_generated.h`, generated from `reflection/reflection.fbs`), validation and traversal follow three steps:

1. **Binary schema validation and loading:** Verify the `.bfbs` buffer with `reflection::VerifySchemaBuffer` and obtain `reflection::Schema` (`root_table()`, `objects()`, `enums()`, `file_ident()`) via `reflection::GetSchema`.
2. **Data buffer validation:**
   * Distinguish standard vs. size-prefixed buffers and check the 4-byte `file_identifier` via `flatbuffers::BufferHasIdentifier` when applicable.
   * Validate structural bounds against `reflection::Schema` and the root `reflection::Object` using `flatbuffers::Verify` or `flatbuffers::VerifySizePrefixed`.
3. **Untyped root access and traversal:** Obtain the root `flatbuffers::Table` via `flatbuffers::GetAnyRoot` or `flatbuffers::GetAnySizePrefixedRoot`, then inspect fields, inline `flatbuffers::Struct` values, nested tables, enums (`reflection::Enum` / `reflection::EnumVal`), and vectors using `reflection::Object`, `reflection::Field`, and `reflection::Type` (`reflection::BaseType`).

#### 3.2 Rebuilding via `FlatBufferBuilder` (No In-Place Growth)

Because variable-size FlatBuffer elements (`string`, `vector`, and newly populated `table` fields) cannot be grown safely in place across arbitrary buffers, ImFlatBuffers never performs in-place resizing. Instead, edits produce a **new FlatBuffer** serialized bottom-up with `flatbuffers::FlatBufferBuilder` (`flatbuffers/flatbuffer_builder.h`):

1. Serialize child strings (`CreateString`), nested tables, and vectors (`CreateVector`) first to obtain their offsets.
2. Between `StartTable` and `EndTable`, write non-`deprecated` scalar fields (`AddElement`, respecting schema defaults), inline structs (`AddStruct`), and child offsets (`AddOffset`).
3. Finalize the root table with `Finish` or `FinishSizePrefixed` (passing the schema's `file_identifier` when present).

### 4. Initial Type Scope and Dear ImGui Mapping

#### 4.1 Supported Types and Attributes

| Category | Initial Version Scope | Planned Dear ImGui Widget Mapping |
| :--- | :--- | :--- |
| Boolean | `bool` | `ImGui::Checkbox` |
| Integers | 8-bit to 64-bit signed and unsigned integers (`byte` / `ubyte`, `short` / `ushort`, `int` / `uint`, `long` / `ulong`) | `ImGui::InputScalar` with matching `ImGuiDataType_` |
| Floating-point | `float`, `double` | `ImGui::InputScalar` |
| Enumerations | `enum` (`reflection::Enum` / `reflection::EnumVal`) | `ImGui::BeginCombo` / `ImGui::EndCombo` |
| Strings | `string` | `ImGui::InputText` (use of `misc/cpp/imgui_stdlib.h` to be finalized at implementation) |
| Composites | `struct`, `table`, nested `table` | Hierarchical `ImGui::TreeNodeEx` / `ImGui::TreePop` scoped with `ImGui::PushID` / `ImGui::PopID` |
| Vectors | `vector` of the supported types above | Per-element ID scoping with element add/remove/reorder during rebuild |
| Buffer metadata | Default values, `file_identifier`, optional size prefix | Preserved across load and `FlatBufferBuilder` reconstruction |
| Deprecated fields | Fields marked `deprecated` | Displayed as read-only inside `ImGui::BeginDisabled` / `ImGui::EndDisabled` |

#### 4.2 Deferred Features

Per [`docs/decisions.md`](./decisions.md), the following are explicitly deferred beyond the initial milestone:

* `union` and vectors of `union`
* FlexBuffers
* Dear ImGui docking
* Dear ImGui multi-viewport

#### 4.3 Contract Schema (`schemas/demo.fbs`)

[`schemas/demo.fbs`](../schemas/demo.fbs) (`namespace imfb.demo`, `root_type Catalog`, `file_identifier "IMFB"`) defines `ItemKind` (`enum`), `Vec2` (`struct`), `Item` (`table`), and `Catalog` (`table`). Together, `Catalog` and `Item` form a domain-neutral contract dataset covering every initial non-union structural path in the sample: scalars, explicit defaults, enums, strings, inline structs, string vectors, table vectors, recursive nested tables (`children: [Item]`), and the `IMFB` identifier. Remaining integer widths, `double`, `deprecated` fields, and size-prefixed buffers are covered by host round-trip tests in `tests/`.

### 5. SDL3 Sample and WebAssembly (Emscripten) Architecture

#### 5.1 SDL3 Main Callbacks and Rendering

`samples/sdl3/` defines `SDL_MAIN_USE_CALLBACKS` before `<SDL3/SDL_main.h>` and implements the four non-blocking SDL3 lifecycle callbacks instead of `main()`:

* `SDL_AppInit`: Initializes SDL video (`SDL_Init`), creates `SDL_Window` and `SDL_Renderer` (e.g., `SDL_CreateWindowAndRenderer`), creates the Dear ImGui context (`ImGui::CreateContext`), initializes the SDL3 and `SDL_Renderer` backends, and returns an `SDL_AppResult` (`SDL_APP_CONTINUE` or `SDL_APP_FAILURE`).
* `SDL_AppEvent`: Forwards SDL input events to `ImGui_ImplSDL3_ProcessEvent` and handles quit events.
* `SDL_AppIterate`: Runs one non-blocking frame (`ImGui_ImplSDLRenderer3_NewFrame`, `ImGui_ImplSDL3_NewFrame`, `ImGui::NewFrame`, editor UI widgets, `ImGui::Render`, `SDL_RenderClear`, `ImGui_ImplSDLRenderer3_RenderDrawData`, `SDL_RenderPresent`), allowing identical control flow on native OSes and Emscripten.
* `SDL_AppQuit`: Shuts down `ImGui_ImplSDLRenderer3_Shutdown`, `ImGui_ImplSDL3_Shutdown`, `ImGui::DestroyContext`, and SDL window/renderer state.

#### 5.2 Native vs. Browser File I/O

* **Native build:** Reads and writes `.bfbs` schemas and data buffers directly by filesystem path.
* **Browser (Emscripten) build:** Browsers cannot write arbitrarily to the host disk. Files live in Emscripten's in-memory virtual filesystem (`MEMFS`); users load `.bfbs` and data buffers through browser file selection and export rebuilt buffers via browser download.

#### 5.3 Single-Threaded WebAssembly and Dependency Alignment

* **Single-threaded wasm:** Emscripten pthreads (`-pthread`) depend on `SharedArrayBuffer`, which modern browsers block unless the server emits `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp` (COOP/COEP) headers. Because GitHub Pages (planned URL: `https://remyroez.github.io/imflatbuffers/`, **not deployed yet**) cannot attach custom COOP/COEP headers, the WebAssembly target is strictly single-threaded.
* **Version-matched runtimes:** Native tooling comes from `nix develop` and Web tooling from `nix develop .#web`. During implementation, CMake will fetch matching versions of SDL3, Dear ImGui, and FlatBuffers for both host and WebAssembly targets rather than linking Nix's native `sdl3` package into WebAssembly.

### 6. License Boundaries

* Original code in this repository is licensed under the **MIT License** ([`LICENSE`](../LICENSE)).
* Dependencies remain separate under their upstream licenses: **FlatBuffers** (Apache-2.0), **Dear ImGui** (MIT), and **SDL3** (zlib).
* No dependency sources are vendored in the preparation tree, and upstream license notices are never removed or relicensed.

### 7. Unverified Items (`未確認`)

In the current `0.1.0` preparation tree, the following details remain **unverified** (`未確認`) pending implementation:

1. **Exact Dear ImGui backend signatures for the pinned revision (Unverified):** Because Dear ImGui is not yet pinned or fetched in CMake, version-specific signatures in `backends/imgui_impl_sdl3.h`, `backends/imgui_impl_sdlrenderer3.h` (such as the two-argument `ImGui_ImplSDLRenderer3_RenderDrawData(ImDrawData*, SDL_Renderer*)` signature introduced in mid-2024), and `misc/cpp/imgui_stdlib.h` remain **unverified** against the final fetched headers.
2. **Dynamic reconstruction round-trip edge cases (Unverified):** Exact `flatbuffers::FlatBufferBuilder` behavior for default-value retention vs. omission, `deprecated` field preservation/omission during rebuild, and malformed buffer rejection with size prefixes and `file_identifier` is **unverified** until `src/` and `tests/` exist.
3. **CMake cross-target dependency fetching and Emscripten / GitHub Pages runtime behavior (Unverified):** Fetching identical SDL3, Dear ImGui, and FlatBuffers versions across native and `nix develop .#web` builds, browser `MEMFS` file selection/download flow, and GitHub Pages hosting at `https://remyroez.github.io/imflatbuffers/` are **unverified** until implemented.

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
