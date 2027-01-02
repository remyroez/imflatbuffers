# ImFlatBuffers

[English (README.md)](./README.md) | [Web デモを開く](https://remyroez.github.io/imflatbuffers/)

> **現在の状態: `0.1.0` 開発中（M1〜M4 および監査 P1 実装・検証済み・タグ未付与）**  
> **実装・検証済み:** C++20 リフレクション編集コアライブラリ（`imflatbuffers`）、ホストテスト 36 ケース（`imfb_tests`、最小ヘッドレス `Draw()` 含む）、ネイティブ／シングルスレッド WebAssembly SDL3 サンプル（[`samples/sdl3/`](./samples/sdl3/README.ja.md)）、統合 GitHub Actions CI（Linux `debug`/`sanitize`/`release`・`Web`・`gitleaks`）、および GitHub Pages 公開デモ（`https://remyroez.github.io/imflatbuffers/`）。

## 概要

**ImFlatBuffers** は、FlatBuffers のバイナリスキーマ（`.bfbs`）とデータバッファから実行時に Dear ImGui の編集 UI を組み立て、編集結果を新しい FlatBuffer として書き戻す C++20 ライブラリです。

* **実行時スキーマ駆動:** `.bfbs` とデータバッファを実行時に受け取ります。未知のスキーマを開くために、`flatc` が生成する C++ オブジェクト API やライブラリの再コンパイルを前提としません。
* **現時点の非対応型に関する注意:** `union`、`union` の `vector`、固定長 `array`、64 ビットオフセット / `Vector64` を含むスキーマは、現時点では `Load()` / `CreateEmpty()` で **`ImFbErrorCode_UnsupportedType` により全体拒否**されます（部分的には開きません）。また、FlatBuffer 内の共有テーブルはデコード時に独立編集できる木へ展開されます。
* **ウィンドウ系に依存しないコア:** ライブラリ本体（`include/imflatbuffers.h` と `src/`）は標準 C++20（`CMAKE_CXX_EXTENSIONS OFF`）とし、SDL や OS ファイルダイアログへ依存しません。サンプルアプリは [`samples/sdl3/README.ja.md`](./samples/sdl3/README.ja.md) に分離しています。

## ホストアプリへの最小組み込み例（開発段階）

> **現時点の組み込み前提:** まだ CMake `install()` / パッケージ設定は未提供であり、`imflatbuffers` は同梱の Dear ImGui `v1.93.1`（`imfb_imgui`）を `PUBLIC` リンクします。現段階では `add_subdirectory()`（`PATH` 上に `flatc 25.12.19` が必須）で利用し、ホスト側も同じ `imfb_imgui` ターゲットを共有してください（別版 ImGui との併存には未対応）。コア／ImGui のターゲット分割とホスト ImGui 注入は、最初のリリース・タグ付け前に対応する計画です。

```cpp
#include "imflatbuffers.h"
#include "imgui.h"

// 実行時の .bfbs とデータバッファを読み込む:
auto loaded = ImFlatBuffers::Document::Load(
    schema_bfbs_bytes, data_bytes,
    ImFlatBuffers::LoadOptions{.SizePrefixed = false, .CheckIdentifier = true});
if (!loaded) { /* loaded.Error().Code / Detail を確認 */ }
ImFlatBuffers::Document doc = std::move(loaded).Value();

// 既存の ImGui フレーム・ウィンドウ内で描画:
if (ImGui::Begin("FlatBuffer Inspector")) {
  auto drawn = ImFlatBuffers::Draw(doc);
  if (drawn && doc.IsDirty()) {
    if (auto rebuilt = doc.RebuildAndCommit()) {
      // rebuilt.Value().Bytes を保存・送信
    }
  }
}
ImGui::End();
```

## 公開 API

すべての公開シンボルは名前空間 `ImFlatBuffers` の単一ヘッダ [`include/imflatbuffers.h`](./include/imflatbuffers.h)（ImGui 準拠命名）に収めています。

* バージョン: `VersionMajor`、`VersionMinor`、`VersionPatch`、`VersionString()`（`"0.1.0"`）
* エラー: `ImFbErrorCode`（`ImFbErrorCode_Ok` 等）、`Error`（`Code`、`Detail`）、`Result<T>` / `Result<void>`（`Success`、`Failure`、`Value`、`Error`。右辺値 `Value()` は値返しのため一時オブジェクト上の range-for も安全）
* 型: `Document`、`LoadOptions`（`SizePrefixed`、`CheckIdentifier`）、`Buffer`（`Bytes`、`SizePrefixed`）、`ImFbPresence`（`ImFbPresence_Absent`、`ImFbPresence_Present`）、`ImFbFieldKind`（`ImFbFieldKind_Bool` 等）、`FieldView`、`DrawResult`
* UI エントリ: `Draw(Document&)`

主な契約:

* `include/imflatbuffers.h` は PIMPL で内部実装を隠蔽しており、FlatBuffers・Dear ImGui・SDL のヘッダを一切 include しません。
* 公開 API は例外を外へ出しません。失敗した呼び出しは `Document` を変更せず、無変更の成功操作（absent への `Clear`、present への `SetPresent`、格納バイト同一の setter、同長 `VectorResize`、同一添字 `VectorSwap`）は `IsDirty()` を立てません。
* `Document::CreateEmpty()` はルートに `(required)` フィールドがあっても新規作成できるよう成功します。保存時は `BaselineBytes()` ではなく `Rebuild()` / `RebuildAndCommit()` の戻り値を使ってください。
* `Draw(Document&)` は呼び出し側が開いた ImGui ウィンドウ内にフィールドツリーだけを描画します（`NewFrame`、`Render`、`Begin` / `End` は呼びません）。有効な ImGui コンテキストが無ければ `ImFbErrorCode_NoImGuiContext` を返します。

## 編集モデルと型範囲

### `FlatBufferBuilder` による再構築（インプレース延長なし）

編集はメモリ上の木に保持し（共有テーブルは独立ノードへ展開）、書き戻し時は毎回新しい `flatbuffers::FlatBufferBuilder`（`ForceDefaults(true)`）で**新しいバッファを構築**します。

* **absent・既定値・optional スカラーの区別:** 再構築時は `absent` なフィールドを書かず、`present` なフィールド（既定値と同じスカラー、明示設定した optional スカラー `= null`、空文字列、長さ 0 の `vector`、空 `table` を含む）だけを書きます。absent の optional スカラーに対する getter は 0 相当を返すため、有無は `Presence()` で判定してください。
* **`deprecated` フィールド:** UI では読み取り専用表示（`BeginDisabled` / `EndDisabled`）とし、変更 API は `ImFbErrorCode_ReadOnly` を返します。再構築時は **`present` な `deprecated` 値を変えずにそのまま写し、`absent` は書きません**。

### 扱う型と後回し項目

* **対応済み:** `bool`、8〜64 ビット符号付き・符号なし整数（`byte`〜`ulong`）、`float`、`double`、`enum`、optional スカラー（`= null`）、`string`、`struct`、`table`（入れ子深度 64 まで）、上記型の `vector`、既定値、`(required)`、4 バイト `file_identifier`、明示的な 32 ビットサイズ接頭辞（`LoadOptions::SizePrefixed`）、`deprecated` フィールド（読み取り専用・値保持）。
* **後回し・拒否対象:** `union`、`union` の `vector`、固定長 `array`、64 ビットオフセット / `Vector64`（`ImFbErrorCode_UnsupportedType` で拒否）、FlexBuffers、Dear ImGui のドッキングおよびマルチビューポート。

### 契約スキーマ（`schemas/demo.fbs`）

[`schemas/demo.fbs`](./schemas/demo.fbs)（`namespace imfb.demo`、`root_type Catalog`、`file_identifier "IMFB"`）は `Catalog`、`Item`、`Vec2`、`ItemKind` を定義します。その他の確認用スキーマは `schemas/`（`scalars`、`notes`、`settings`、`unsupported_union`）、テスト用スキーマは `tests/schemas/` にあります。

## 依存関係とライセンス境界

外部依存は vendoring せず、[`cmake/imfb_dependencies.cmake`](./cmake/imfb_dependencies.cmake) で CMake `FetchContent` により確認済みコミット SHA で固定取得します（`GIT_SHALLOW` なし）。上流ライセンス表記は維持し、MIT へ再許諾しません。Nix の `flatbuffers` や `sdl3` ライブラリはリンクせず、環境から使うのは `flatc`（`25.12.19`）だけです。

| コンポーネント | 参照版 / 固定コミット SHA | ライセンス | 取得条件 |
| :--- | :--- | :--- | :--- |
| ImFlatBuffers（自作コード） | 本リポジトリ | [MIT](./LICENSE) | — |
| FlatBuffers | `v25.12.19` (`7e163021e59cca4f8e1e35a7c828b5c6b7915953`) | Apache-2.0 | 常に |
| Dear ImGui | `v1.93.1` (`1ddd7ee13d12cf2663ca175141e38398fab39711`、ドッキングなし) | MIT | 常に（静的ライブラリ `imfb_imgui` + `imgui_stdlib.cpp`） |
| SDL3（サンプル専用） | `release-3.4.22` (`4efb4a0d95e8187a77f2574d197e6843e483c5bf`) | zlib（同梱 `yuv2rgb`: BSD 3-Clause） | `IMFB_BUILD_SAMPLE=ON` のときのみ |

## ビルド・テスト・サンプル

Nix Flake シェル（[`flake.nix`](./flake.nix)、または [`.envrc`](./.envrc) による `direnv`）を使います。configure 時に `flatc --version` が `25.12.19` を含まない場合はエラーになります。

[`CMakePresets.json`](./CMakePresets.json)（`debug` / `sanitize` / `release`）では `IMFB_BUILD_TESTS=ON` と `IMFB_BUILD_SAMPLE=ON` が有効です。

```bash
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
nix develop -c ctest --preset debug --no-tests=error --output-on-failure

nix develop -c cmake --preset sanitize
nix develop -c cmake --build --preset sanitize
nix develop -c ctest --preset sanitize --no-tests=error --output-on-failure
```

SDL3 なしでコアライブラリと自前 C++20 ホストテスト 36 ケース（`imfb_tests`、最小ヘッドレス ImGui `Draw()` テスト含む）のみビルドする場合:

```bash
nix develop -c cmake -S . -B build/core-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/core-debug
nix develop -c ctest --test-dir build/core-debug --no-tests=error --output-on-failure
```

ネイティブおよび WebAssembly サンプル（`imfb_sample`）の操作説明やビルド手順は [`samples/sdl3/README.ja.md`](./samples/sdl3/README.ja.md)（[English](./samples/sdl3/README.md)）を参照してください。

## Web デモと CI

* **公開 Web デモ:** [https://remyroez.github.io/imflatbuffers/](https://remyroez.github.io/imflatbuffers/)（`nix develop .#web` でビルドしたシングルスレッド WebAssembly、`THIRD_PARTY_LICENSES.txt` 同梱）。
* **統合 CI:** [`.github/workflows/ci.yml`](./.github/workflows/ci.yml) で Linux `Native (debug / sanitize / release)`、`Web (Emscripten single-threaded)`（`THIRD_PARTY_LICENSES.txt` と `wasm-opt` 検査含む）、および全履歴 `gitleaks` を実行し、`main` で全ジョブが成功した場合のみ GitHub Pages へデプロイします。

## 検証状況と既知の制限

* **検証済み:** macOS arm64（`debug` / `sanitize` / `release` 各 36/36・ネイティブサンプル・Web ビルド＋`wasm-opt`）、Linux x86_64 CI（`debug` / `sanitize` / `release` 各 36/36・Web ビルド＋ライセンス検査＋`wasm-opt`・`gitleaks`・GitHub Pages 実配信）、およびデスクトップ 1 ブラウザでの Web デモ手動確認（Open/Save/キャンセル復帰/サイズ接頭辞/必須ガード/Licenses、2027-01-02）。
* **既知の制限・未検証事項:**
  * `flatc 25.12.19` では `default_integer` が符号付き 64 ビット（`int64_t`）のため、`INT64_MAX` を超える `ulong` 既定値には制限があります。
  * 現段階は開発者自身・デモ用の信頼済み入力を前提としています（共有文字列の展開サイズ上限は次フェーズ予定）。
  * Windows ビルド／CI、および残りデスクトップ・モバイルブラウザでの手動検証は未実施です。

## 文書・セキュリティ

* [English README (`README.md`)](./README.md)
* [サンプル README (`samples/sdl3/README.ja.md`)](./samples/sdl3/README.ja.md) / [English](./samples/sdl3/README.md)
* [確定事項 (`docs/decisions.md`)](./docs/decisions.md)
* [アーキテクチャ設計 (`docs/architecture.md`)](./docs/architecture.md)
* [ロードマップ (`docs/roadmap.md`)](./docs/roadmap.md)
* [変更履歴 (`CHANGELOG.md`)](./CHANGELOG.md)
* [セキュリティポリシー (`SECURITY.md`)](./SECURITY.md)
* [M1〜M3 実装契約アーカイブ (`docs/m1-m3-plan.md`)](./docs/m1-m3-plan.md)
* [ライセンス (`LICENSE`)](./LICENSE)
