# ImFlatBuffers

[English (README.md)](./README.md)

> **現在の状態: M1〜M4 実装済み（`0.1.0`）**  
> **実装済み:** C++20 リフレクション編集コアライブラリ（`imflatbuffers`）、ホストテスト 26 ケース（`imfb_tests`）、ネイティブ／WebAssembly サンプル（[`samples/sdl3/`](./samples/sdl3/README.ja.md)）、および GitHub Actions CI / Pages 配信ワークフロー。  
> **未完了:** GitHub Pages の実配信確認（ワークフロー push およびリポジトリ設定での Pages 有効化が必要）。

## 概要

**ImFlatBuffers** は、FlatBuffers のバイナリスキーマ（`.bfbs`）とデータバッファから実行時に Dear ImGui の編集 UI を組み立て、編集結果を新しい FlatBuffer として書き戻す C++20 ライブラリです。

* **実行時スキーマ駆動:** 任意の `.bfbs` とデータバッファを実行時に受け取ります。未知のスキーマを開くために、`flatc` が生成する C++ オブジェクト API やライブラリの再コンパイルを前提としません。
* **ウィンドウ系に依存しないコア:** ライブラリ本体（`include/imflatbuffers.h` と `src/`）は標準 C++20（`CMAKE_CXX_EXTENSIONS OFF`）とし、ウィンドウ管理やプラットフォーム入出力へ依存しません。サンプルアプリは [`samples/sdl3/README.ja.md`](./samples/sdl3/README.ja.md) に分離しています。

## 公開 API

すべての公開シンボルは名前空間 `ImFlatBuffers` の単一ヘッダ [`include/imflatbuffers.h`](./include/imflatbuffers.h)（ImGui 準拠の命名規則）に収めています。

* バージョン: `VersionMajor`、`VersionMinor`、`VersionPatch`、`VersionString()`（`"0.1.0"`）
* エラー: `ImFbErrorCode`（`ImFbErrorCode_Ok` 等）、`Error`（`Code`、`Detail`）、`Result<T>` / `Result<void>`（`Success`、`Failure`、`Value`、`Error`）
* 型: `Document`、`LoadOptions`（`SizePrefixed`、`CheckIdentifier`）、`Buffer`（`Bytes`、`SizePrefixed`）、`ImFbPresence`（`ImFbPresence_Absent`、`ImFbPresence_Present`）、`ImFbFieldKind`（`ImFbFieldKind_Bool` 等）、`FieldView`、`DrawResult`
* UI エントリ: `Draw(Document&)`

* `include/imflatbuffers.h` は PIMPL で内部実装を隠蔽しており、FlatBuffers・Dear ImGui・SDL のヘッダを一切 include しません。
* 公開 API は例外を外へ出さず、`Result<T>` と `ImFbErrorCode` でエラーを返します。失敗した呼び出しは `Document` の状態を変更しません。
* `Document` は `Load()` / `CreateEmpty()`、`.` と 10 進 `[n]` によるパス指定の読み書き（例: `items[0].position.x`、ルート一覧は `Fields("")`）、`Presence()` / `SetPresent()` / `Clear()`、`IsDirty()` / `Revert()`、`Rebuild()` / `RebuildAndCommit()` を提供します。
* `Draw(Document&)` は呼び出し側が開いた ImGui ウィンドウ内にフィールドツリーだけを描画します（`NewFrame`、`Render`、`Begin` / `End` は呼びません）。有効な ImGui コンテキストが無い場合は `ImFbErrorCode_NoImGuiContext` を返します。

## 編集モデルと型範囲

### `FlatBufferBuilder` による再構築（インプレース延長なし）

編集はメモリ上のツリーに保持し、書き戻し時は毎回新しい `flatbuffers::FlatBufferBuilder`（`ForceDefaults(true)`）で**新しいバッファを構築**します。既存バッファ内で文字列や `vector` をその場で延長しません。

* **absent とデフォルト値の区別:** 再構築時は `absent` なフィールドを書かず、`present` なフィールド（スキーマ既定値と同じスカラー、空文字列、長さ 0 の `vector`、空 `table` を含む）だけを書きます。そのため往復後も `Presence()` で区別できます。
* **`deprecated` フィールド:** UI では `BeginDisabled` / `EndDisabled` で読み取り専用表示とし、変更 API は `ImFbErrorCode_ReadOnly` を返します。再構築時は **`present` な `deprecated` 値を変えずにそのまま写し、`absent` な `deprecated` フィールドは書きません**。

### 扱う型と後回し項目

* **M1〜M3 で実装済みの対象:**
  * `bool`
  * 8〜64 ビットの符号付き・符号なし整数（`byte` / `ubyte`、`short` / `ushort`、`int` / `uint`、`long` / `ulong`）
  * `float`、`double`
  * `enum`
  * `string`
  * `struct`、`table`（入れ子深度 64 まで）
  * 上記型の `vector`
  * デフォルト値、`(required)` フィールド検査、4 バイト `file_identifier`、32 ビットサイズ接頭辞の有無（`LoadOptions::SizePrefixed` で明示指定、自動判定なし）
  * `deprecated` フィールド（読み取り専用。再構築時に `present` な値はそのまま写し、`absent` は書かない）
* **後回し・未対応（M1〜M3 対象外）:**
  * `union`、`union` の `vector`、固定長 `array`（および 64 ビットオフセット / `Vector64`）— `Load` / `CreateEmpty` 時に `ImFbErrorCode_UnsupportedType` で拒否
  * FlexBuffers
  * Dear ImGui のドッキング（`IMGUI_ENABLE_DOCKING` 未定義）およびマルチビューポート

### 契約スキーマ（`schemas/demo.fbs`）

[`schemas/demo.fbs`](./schemas/demo.fbs)（`namespace imfb.demo`、`root_type Catalog`、`file_identifier "IMFB"`）は `Catalog`、`Item`、`Vec2`（`struct`）、`ItemKind`（`enum`）を定義し、スカラー、既定値、`enum`、`string`、インライン `struct`、文字列／`table` の `vector`、再帰入れ子 `table`（`children: [Item]`）をサンプルで確認します。その他の整数幅、`double`、`(required)`、`(deprecated)`、サイズ接頭辞、拒否対象スキーマは `tests/schemas/` で網羅しています。

## 依存関係とライセンス境界

外部依存はリポジトリへ同梱（vendoring）せず、[`cmake/imfb_dependencies.cmake`](./cmake/imfb_dependencies.cmake) で CMake `FetchContent` により固定タグから取得します。展開先の上流ライセンス表記は維持し、MIT へ再許諾しません。Nix の `flatbuffers` ライブラリはリンクせず、Nix シェルから使うのは `flatc` 実行ファイル（`25.12.19`）だけです。

| コンポーネント | 取得元 / 固定タグ | ライセンス | 取得条件 |
| :--- | :--- | :--- | :--- |
| ImFlatBuffers（自作コード） | 本リポジトリ | [MIT](./LICENSE) | — |
| FlatBuffers | `v25.12.19` | Apache-2.0 | 常に |
| Dear ImGui | `v1.93.1`（ドッキングなし） | MIT | 常に（`misc/cpp/imgui_stdlib.cpp` を含む静的ライブラリ `imfb_imgui` として構築） |
| SDL3（サンプル専用） | `release-3.4.22` | zlib | `IMFB_BUILD_SAMPLE=ON` のときのみ |

## ビルド・テスト・ネイティブサンプル

ネイティブ開発環境は Nix Flake（[`flake.nix`](./flake.nix)、または [`.envrc`](./.envrc) による `direnv`）を使います。configure 時に `flatc --version` が `25.12.19` を含まない場合はエラーになります。

> **プリセットに関する注意:** [`CMakePresets.json`](./CMakePresets.json)（`debug` / `sanitize` / `release`）では `IMFB_BUILD_TESTS=ON` と `IMFB_BUILD_SAMPLE=ON` が有効です。`nix develop -c cmake --preset debug`、`--build --preset debug`、`ctest --preset debug`（または `sanitize`）で一括実行できます。

### コアライブラリとホストテスト（`imfb_tests`）

テストは外部フレームワークを使わない自前 C++20 ランナー（`tests/document_tests.cpp`、26 ケース）で、CTest に `imfb_tests` として登録されます。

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

### サンプルアプリ（`imfb_sample`）

ネイティブサンプルは [`samples/sdl3/`](./samples/sdl3/README.ja.md) にあり、`-DIMFB_BUILD_SAMPLE=ON`（既定プリセットでも有効）でビルドできます。ビルド／起動手順、UI 操作、同梱スキーマ、SDL3 連携の解説は [`samples/sdl3/README.ja.md`](./samples/sdl3/README.ja.md)（[English](./samples/sdl3/README.md)）を参照してください。

## 既知の制限と未検証事項

* **`flatc 25.12.19` における `INT64_MAX` 超の `ulong` 既定値:** FlatBuffers リフレクションスキーマの `default_integer` は符号付き 64 ビット（`int64_t`）で表現されるため、`flatc 25.12.19` で `INT64_MAX` を超える `ulong` の既定値を扱うことには制限があります。
* **未検証事項:** Linux、Windows、`Release` ビルド、および Emscripten / WebAssembly ビルド（`nix develop .#web`）。

## Web デモと CI（M4）

`nix develop .#web` によるシングルスレッド Emscripten ビルドと、GitHub Actions ワークフロー（`.github/workflows/ci.yml` / `.github/workflows/pages.yml`）を備えています。Web ビルドとローカル確認手順は [`samples/sdl3/README.ja.md`](./samples/sdl3/README.ja.md)（[English](./samples/sdl3/README.md)）を参照してください。

* **予定する Web デモ URL:** `https://remyroez.github.io/imflatbuffers/`（**push と GitHub Pages 設定後の実配信確認は未実施**）。

## 文書へのリンク

* [English README (`README.md`)](./README.md)
* [サンプル README (`samples/sdl3/README.ja.md`)](./samples/sdl3/README.ja.md) / [English](./samples/sdl3/README.md)
* [確定事項 (`docs/decisions.md`)](./docs/decisions.md)
* [M1〜M3 実装契約 (`docs/m1-m3-plan.md`)](./docs/m1-m3-plan.md)
* [アーキテクチャ設計 (`docs/architecture.md`)](./docs/architecture.md)
* [ロードマップ (`docs/roadmap.md`)](./docs/roadmap.md)
* [変更履歴 (`CHANGELOG.md`)](./CHANGELOG.md)
* [ライセンス (`LICENSE`)](./LICENSE)
