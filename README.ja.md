# ImFlatBuffers

[English (README.md)](./README.md)

> **現在の状態: 準備ツリー（`0.1.0`）**  
> 現在のリポジトリにあるのは**準備ツリー（ビルド骨格、[`include/imflatbuffers/version.hpp`](./include/imflatbuffers/version.hpp) のバージョン文字列、デモ用 [`schemas/demo.fbs`](./schemas/demo.fbs)、Nix Flake、決定記録）だけ**です。  
> **未実装:** Dear ImGui によるリフレクション編集 UI、FlatBuffer の再構築、テスト、SDL3 サンプル、Emscripten（WebAssembly）対応、GitHub Pages への配信はいずれもまだ実装されていません。

## 概要

**ImFlatBuffers** は、FlatBuffers のバイナリスキーマ（`.bfbs`）とデータバッファから実行時に Dear ImGui の編集 UI を組み立て、編集結果を新しい FlatBuffer として書き戻す開発中の C++20 ライブラリです。

* **実行時スキーマ駆動:** スキーマ入力の正は実行時の `.bfbs` とデータバッファです。未知のスキーマを開くために、`flatc` が生成する C++ オブジェクト API やライブラリの再コンパイルを前提としません。
* **ウィンドウ系に依存しないコア:** ライブラリ本体（`include/imflatbuffers/` と `src/`）は標準 C++20（`CMAKE_CXX_EXTENSIONS OFF`）とし、SDL に依存しません。ウィンドウ管理、イベントループ、ファイル入出力は `samples/sdl3/` に分離します。

## 確定した編集モデル

### `FlatBufferBuilder` による再構築（インプレース延長なし）

編集は `.bfbs` から得たリフレクション情報（`reflection::Schema`）を読み取り、`flatbuffers::FlatBufferBuilder` で**新しいバッファを構築する**方式を採ります。既存バッファ内で文字列や `vector` をその場で延長（インプレース拡張）する方式は採りません。

### 初期バージョンの型範囲と後回し項目

[`docs/decisions.md`](./docs/decisions.md) で確定している初期バージョンの対象範囲は次のとおりです。

* **初期バージョンで扱う範囲:**
  * `bool`
  * 8〜64 ビットの符号付き・符号なし整数（`byte` / `ubyte`、`short` / `ushort`、`int` / `uint`、`long` / `ulong`）
  * `float`、`double`
  * `enum`
  * `string`
  * `struct`、`table`（`table` の入れ子を含む）
  * 上記型の `vector`
  * デフォルト値、ファイル識別子（`file_identifier`）、サイズ接頭辞（size prefix）の有無
  * `deprecated` フィールド（表示し、編集不可の読み取り専用とする）
* **後回し（初期バージョン対象外）:**
  * `union` および `union` の `vector`
  * FlexBuffers
  * Dear ImGui のドッキングおよびマルチビューポート

### 契約スキーマ（`schemas/demo.fbs`）

[`schemas/demo.fbs`](./schemas/demo.fbs)（`namespace imfb.demo`、`root_type Catalog`、`file_identifier "IMFB"`）は、`Catalog`、`Item`、`Vec2`（`struct`）、`ItemKind`（`enum`）を定義しています。`Catalog` と `Item` は、初期型範囲のうち `union` を除く経路（スカラー、デフォルト値、`enum`、`string`、`struct`、`string` や `table` の `vector`、`children: [Item]` による `table` の入れ子、ファイル識別子 `IMFB`）をサンプルで確認するための契約データです。ビルド時に `flatc` で `.bfbs` へ変換して利用する計画です。

## ライセンス境界

* **本リポジトリの自作コード:** [MIT License](./LICENSE)
* **外部依存ライブラリ（各上流ライセンスのまま分離）:**
  * **FlatBuffers:** Apache-2.0
  * **Dear ImGui:** MIT
  * **SDL (SDL3):** zlib

現在の準備ツリーには依存ライブラリのソースコードを同梱（vendoring）していません。また、依存ソースのライセンス表記を消したり、本リポジトリの MIT ライセンスへ再許諾・書き換えたりしません。

## 現在のビルド方法

ネイティブ開発環境は Nix Flake（[`flake.nix`](./flake.nix)、または [`.envrc`](./.envrc) による `direnv`）で揃えます。ホスト環境の Homebrew 等への開発ライブラリ導入は前提としません。

準備ツリーでは `IMFB_BUILD_TESTS` と `IMFB_BUILD_SAMPLE` は既定で `OFF` であり、対応する実装ソースが追加される前に `ON` にすると CMake が `FATAL_ERROR` で停止します。現在構成されるのは C++20 の `INTERFACE` ターゲット `imflatbuffers` のみです。

準備ツリーで実行確認済みのコマンド（2027-01-01、`nix develop` 環境で確認）:

```bash
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
nix develop -c flatc --binary --schema -o build/debug schemas/demo.fbs
```

* `cmake --preset debug` により `build/debug` へ Ninja ビルド構成が生成されます。
* `cmake --build --preset debug` は、現在 `INTERFACE` ライブラリのみのため `ninja: no work to do.` で正常終了します。
* `flatc --binary --schema` は `schemas/demo.fbs` を受け付けてバイナリスキーマを生成します（`*.bfbs` はビルド生成物として `.gitignore` で除外されています）。

## これから実装するサンプルと Web デモ

> 以下のサンプルおよび Web デモはすべて今後の実装予定であり、現在は未実装・未配信です。

* **SDL3 メインコールバックによる共通エントリポイント:** `samples/sdl3/` は SDL3 のメインコールバック（`SDL_MAIN_USE_CALLBACKS`、`SDL_AppInit`、`SDL_AppIterate`、`SDL_AppEvent`、`SDL_AppQuit`）で実装し、ネイティブと Emscripten で同じ入口を共有します（Emscripten でブロックするメインループを使いません）。描画は SDL3 の `SDL_Renderer` と Dear ImGui の SDL3 / `SDL_Renderer` バックエンドを組み合わせる予定です。
* **ネイティブ版の入出力:** ファイルパスを指定して `.bfbs` とデータバッファを読み書きします。
* **ブラウザ版の入出力:** ブラウザからは実ディスク上の任意パスへ直接書き込めないため、Web 向け環境（`nix develop .#web`）では Emscripten のメモリ上の仮想ファイルシステム（`MEMFS`）を利用し、ファイル選択で `.bfbs` とデータバッファを読み込み、編集後のバッファはダウンロードとして書き出します。
* **シングルスレッド WebAssembly:** GitHub Pages では `SharedArrayBuffer` に必要な `Cross-Origin-Opener-Policy` / `Cross-Origin-Embedder-Policy`（COOP/COEP）ヘッダを付与できないため、WebAssembly ビルドはシングルスレッドとします。
* **予定する Web デモ URL:** `https://remyroez.github.io/imflatbuffers/`（**現在はまだ配信していません**）。

## 文書へのリンク

* [English README (`README.md`)](./README.md)
* [確定事項 (`docs/decisions.md`)](./docs/decisions.md)
* [アーキテクチャ設計 (`docs/architecture.md`)](./docs/architecture.md)
* [ロードマップ (`docs/roadmap.md`)](./docs/roadmap.md)
* [変更履歴 (`CHANGELOG.md`)](./CHANGELOG.md)
* [ライセンス (`LICENSE`)](./LICENSE)
