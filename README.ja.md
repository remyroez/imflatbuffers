# ImFlatBuffers

[English (README.md)](./README.md)

> **現在の状態: 統合ブランチで M1〜M3 実装済み（`0.1.0`、`main` 統合前）**  
> **実装済み:** C++20 リフレクション編集コアライブラリ（`imflatbuffers`）、ホストテスト 23 ケース（`imfb_tests`）、ネイティブ SDL3 サンプル（`imfb_sample`）、および固定タグによる `FetchContent` 依存取得。  
> **未完了・未実装:** `main` へのマージ、`CMakePresets.json` のテスト／サンプル設定の `ON` 化、および M4（Emscripten / WebAssembly ビルド、ブラウザの `MEMFS` 入出力、CI、GitHub Pages 配信）。

## 概要

**ImFlatBuffers** は、FlatBuffers のバイナリスキーマ（`.bfbs`）とデータバッファから実行時に Dear ImGui の編集 UI を組み立て、編集結果を新しい FlatBuffer として書き戻す C++20 ライブラリです。

* **実行時スキーマ駆動:** 任意の `.bfbs` とデータバッファを実行時に受け取ります。未知のスキーマを開くために、`flatc` が生成する C++ オブジェクト API やライブラリの再コンパイルを前提としません。
* **ウィンドウ系に依存しないコア:** ライブラリ本体（`include/imflatbuffers/` と `src/`）は標準 C++20（`CMAKE_CXX_EXTENSIONS OFF`）とし、SDL を include せず依存しません。ウィンドウ管理、イベントループ、OS ファイルダイアログは `samples/sdl3/` に分離しています。

## 公開 API

すべての公開シンボルは名前空間 `imflatbuffers` の 5 つのヘッダに収めています。

| ヘッダ | 役割 |
| :--- | :--- |
| [`include/imflatbuffers/version.hpp`](./include/imflatbuffers/version.hpp) | `version_major`、`version_minor`、`version_patch`、`version_string()`（`"0.1.0"`） |
| [`include/imflatbuffers/error.hpp`](./include/imflatbuffers/error.hpp) | `ErrorCode`、`Error`、`Result<T>`、`Result<void>`（例外を送出しないエラー返却） |
| [`include/imflatbuffers/document.hpp`](./include/imflatbuffers/document.hpp) | `Document`、`LoadOptions`、`Buffer`、`Presence`、`FieldKind`、`FieldView`、`DrawResult` |
| [`include/imflatbuffers/editor.hpp`](./include/imflatbuffers/editor.hpp) | `draw(Document&)`（`<imgui.h>` を include する唯一の公開ヘッダ） |
| [`include/imflatbuffers/imflatbuffers.hpp`](./include/imflatbuffers/imflatbuffers.hpp) | 上記 4 ヘッダをまとめて読み込むアンブレラヘッダ |

* `document.hpp` は PIMPL で内部実装を隠蔽しており、FlatBuffers・Dear ImGui・SDL のヘッダを一切 include しません。
* 公開 API は例外を外へ出さず、`Result<T>` と `ErrorCode` でエラーを返します。失敗した呼び出しは `Document` の状態を変更しません。
* `Document` は `load()` / `create_empty()`、`.` と 10 進 `[n]` によるパス指定の読み書き（例: `items[0].position.x`、ルート一覧は `fields("")`）、`presence()` / `set_present()` / `clear()`、`dirty()` / `revert()`、`rebuild()` / `rebuild_and_commit()` を提供します。
* `draw(Document&)` は呼び出し側が開いた ImGui ウィンドウ内にフィールドツリーだけを描画します（`NewFrame`、`Render`、`Begin` / `End` は呼びません）。有効な ImGui コンテキストが無い場合は `ErrorCode::NoImGuiContext` を返します。

## 編集モデルと型範囲

### `FlatBufferBuilder` による再構築（インプレース延長なし）

編集はメモリ上のツリーに保持し、書き戻し時は毎回新しい `flatbuffers::FlatBufferBuilder`（`ForceDefaults(true)`）で**新しいバッファを構築**します。既存バッファ内で文字列や `vector` をその場で延長しません。

* **absent とデフォルト値の区別:** 再構築時は `absent` なフィールドを書かず、`present` なフィールド（スキーマ既定値と同じスカラー、空文字列、長さ 0 の `vector`、空 `table` を含む）だけを書きます。そのため往復後も `presence()` で区別できます。
* **`deprecated` フィールド:** UI では `BeginDisabled` / `EndDisabled` で読み取り専用表示とし、変更 API は `ErrorCode::ReadOnly` を返します。再構築時は **`present` な `deprecated` 値を変えずにそのまま写し、`absent` な `deprecated` フィールドは書きません**。

### 扱う型と後回し項目

* **M1〜M3 で実装済みの対象:**
  * `bool`
  * 8〜64 ビットの符号付き・符号なし整数（`byte` / `ubyte`、`short` / `ushort`、`int` / `uint`、`long` / `ulong`）
  * `float`、`double`
  * `enum`
  * `string`
  * `struct`、`table`（入れ子深度 64 まで）
  * 上記型の `vector`
  * デフォルト値、`(required)` フィールド検査、4 バイト `file_identifier`、32 ビットサイズ接頭辞の有無（`LoadOptions::size_prefixed` で明示指定、自動判定なし）
  * `deprecated` フィールド（読み取り専用。再構築時に `present` な値はそのまま写し、`absent` は書かない）
* **後回し・未対応（M1〜M3 対象外）:**
  * `union`、`union` の `vector`、固定長 `array`（および 64 ビットオフセット / `Vector64`）— `load` / `create_empty` 時に `ErrorCode::UnsupportedType` で拒否
  * FlexBuffers
  * Dear ImGui のドッキング（`IMGUI_ENABLE_DOCKING` 未定義）およびマルチビューポート

### 契約スキーマ（`schemas/demo.fbs`）

[`schemas/demo.fbs`](./schemas/demo.fbs)（`namespace imfb.demo`、`root_type Catalog`、`file_identifier "IMFB"`）は `Catalog`、`Item`、`Vec2`（`struct`）、`ItemKind`（`enum`）を定義し、スカラー、既定値、`enum`、`string`、インライン `struct`、文字列／`table` の `vector`、再帰入れ子 `table`（`children: [Item]`）をサンプルで確認します。その他の整数幅、`double`、`(required)`、`(deprecated)`、サイズ接頭辞、拒否対象スキーマは `tests/schemas/` で網羅しています。

## 依存関係とライセンス境界

外部依存はリポジトリへ同梱（vendoring）せず、[`cmake/imfb_dependencies.cmake`](./cmake/imfb_dependencies.cmake) で CMake `FetchContent` により固定タグから取得します。展開先の上流ライセンス表記は維持し、MIT へ再許諾しません。Nix の `flatbuffers` や `sdl3` ライブラリはリンクせず、Nix シェルから使うのは `flatc` 実行ファイル（`25.12.19`）だけです。

| コンポーネント | 取得元 / 固定タグ | ライセンス | 取得条件 |
| :--- | :--- | :--- | :--- |
| ImFlatBuffers（自作コード） | 本リポジトリ | [MIT](./LICENSE) | — |
| FlatBuffers | `v25.12.19` | Apache-2.0 | 常に |
| Dear ImGui | `v1.93.1`（ドッキングなし） | MIT | 常に（`misc/cpp/imgui_stdlib.cpp` を含む静的ライブラリ `imfb_imgui` として構築） |
| SDL (SDL3) | `release-3.4.22` | zlib | `IMFB_BUILD_SAMPLE=ON` のときのみ |

## ビルド・テスト・ネイティブサンプル

ネイティブ開発環境は Nix Flake（[`flake.nix`](./flake.nix)、または [`.envrc`](./.envrc) による `direnv`）を使います。configure 時に `flatc --version` が `25.12.19` を含まない場合はエラーになります。

> **プリセットに関する注意:** [`CMakePresets.json`](./CMakePresets.json)（`debug` / `sanitize` / `release`）の `IMFB_BUILD_TESTS` と `IMFB_BUILD_SAMPLE` は、`main` 統合時に `ON` へ切り替える予定のため、現在は `OFF` のままです。テストやサンプルをビルドするときは `-DIMFB_BUILD_TESTS=ON` や `-DIMFB_BUILD_SAMPLE=ON` を明示指定してください。

### コアライブラリとホストテスト（`imfb_tests`）

テストは外部フレームワークを使わない自前 C++20 ランナー（`tests/document_tests.cpp`、23 ケース）で、CTest に `imfb_tests` として登録されます。

```bash
# Debug ビルド + テスト（自作ターゲットに -Werror）
nix develop -c cmake -S . -B build/debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/debug
nix develop -c ctest --test-dir build/debug --output-on-failure

# ASan + UBSan ビルド + テスト
nix develop -c cmake -S . -B build/sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sanitize
nix develop -c ctest --test-dir build/sanitize --output-on-failure
```

### ネイティブ SDL3 サンプル（`imfb_sample`）

```bash
# Debug ビルド
nix develop -c cmake -S . -B build/sample -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/sample

# ASan + UBSan ビルド
nix develop -c cmake -S . -B build/sample-sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sample-sanitize
```

`samples/sdl3/` は SDL3 メインコールバック（`SDL_MAIN_USE_CALLBACKS`、`main()` なし）で実装し、`SDL_Renderer` と Dear ImGui の SDL3 / `SDL_Renderer` バックエンドで描画します。ビルド時にコンパイルした `demo.bfbs` を埋め込み、起動時に公開 `Document` API で初期 `Catalog` バッファをメモリ上に作成してすぐ編集できます。編集があったフレームの末尾で自動再構築（`Rebuild` / `Revert` ボタンあり）を行い、非同期の `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog`（ファイル入出力と `Document` 操作はメインスレッドのみ）で `.bfbs` とデータバッファを読み書きします。

## 既知の制限と未検証事項

* **`flatc 25.12.19` における `INT64_MAX` 超の `ulong` 既定値:** FlatBuffers リフレクションスキーマの `default_integer` は符号付き 64 ビット（`int64_t`）で表現されるため、`flatc 25.12.19` で `INT64_MAX` を超える `ulong` の既定値を扱うことには制限があります。
* **macOS の Nix シェルにおける `git` シム回避:** macOS の `nix develop` 内では `DEVELOPER_DIR` が `git` を含まない SDK 専用ディレクトリを指すため、`/usr/bin/git`（`xcrun` シム）が失敗する場合があります。[`cmake/imfb_dependencies.cmake`](./cmake/imfb_dependencies.cmake) は、動作する `GIT_EXECUTABLE` が指定されていない場合に `DEVELOPER_DIR` を外した `xcode-select -p` から実体の `git` を自動解決します。
* **未検証事項:**
  * `imfb_sample` の GUI 手動操作および実 OS のファイルダイアログ動作（サンプルの検証はコンパイルおよびリンクまで）。
  * Linux、Windows、`Release` ビルド、および Emscripten / WebAssembly ビルド（`nix develop .#web`）。

## これから実装する Web デモ（M4 — 未実装）

> Emscripten / WebAssembly 対応および GitHub Pages 配信は**未実装・未配信**です。

* **ブラウザ向けビルド（`nix develop .#web`）:** ネイティブと同じ依存タグを `cmake/imfb_dependencies.cmake` から利用し、GitHub Pages の COOP/COEP 制約に合わせて**シングルスレッド WebAssembly** として構築する計画です。
* **ブラウザ入出力:** Emscripten のメモリ仮想ファイルシステム（`MEMFS`）を使い、ブラウザのファイル選択で読み込み、ダウンロードで書き出す計画です。
* **予定する Web デモ URL:** `https://remyroez.github.io/imflatbuffers/`（**現在未配信**）。

## 文書へのリンク

* [English README (`README.md`)](./README.md)
* [確定事項 (`docs/decisions.md`)](./docs/decisions.md)
* [M1〜M3 実装契約 (`docs/m1-m3-plan.md`)](./docs/m1-m3-plan.md)
* [アーキテクチャ設計 (`docs/architecture.md`)](./docs/architecture.md)
* [ロードマップ (`docs/roadmap.md`)](./docs/roadmap.md)
* [変更履歴 (`CHANGELOG.md`)](./CHANGELOG.md)
* [ライセンス (`LICENSE`)](./LICENSE)
