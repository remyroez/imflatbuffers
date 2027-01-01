# ImFlatBuffers — 確定事項

English summary follows the Japanese section. This file is the leader's locked brief. Narrative documents must follow it and must not describe unimplemented code as if it already exists.

最終更新: 2027-01-01

## 状態

準備コミットである。リフレクション編集ライブラリ、テスト、SDL3 サンプル、Emscripten ビルド、GitHub Pages への配信は未実装。現在ビルドできるのは C++20 のインターフェースライブラリと `imflatbuffers::version_string()` だけである。

## プロダクト

ImFlatBuffers は、FlatBuffers のバイナリスキーマとデータバッファから ImGui の編集 UI を実行時に組み立て、編集結果を新しい FlatBuffer として書き戻す C++20 ライブラリである。

公開リポジトリ: `remyroez/imflatbuffers`  
配置: `/Volumes/Workspace/repos/github.com/remyroez/imflatbuffers`  
予定するデモ URL: `https://remyroez.github.io/imflatbuffers/`

## オーナー確認済みの決定

1. 自作コードのライセンスは MIT。FlatBuffers は Apache-2.0、ImGui は MIT、SDL は zlib のまま依存として分離し、それらのソースをこのライセンスへ書き換えない。
2. 編集はリフレクション情報をもとに新しいバッファを構築する。文字列や vector のその場延長はしない。
3. ライブラリがスキーマを受け取る正は実行時のバイナリスキーマ（`.bfbs`）とデータバッファ。サンプルの `schemas/demo.fbs` はビルド時に `flatc` で `.bfbs` にする。未知のスキーマを開くためにライブラリの再コンパイルは要らない。
4. 利用者向け文書は日英併記。英語は `README.md`、日本語は `README.ja.md`。

## リーダーが固定した範囲

### 言語と構成

* ライブラリもサンプルも C++20。`CMAKE_CXX_EXTENSIONS` は OFF。
* ウィンドウとイベントループはサンプルだけが持つ。ライブラリは SDL に依存しない。
* ネイティブ開発環境は Nix Flake（`direnv` の `use flake`、または `nix develop`）。ホストの Homebrew へ開発ライブラリを入れない。
* Web 用ツールチェーンは `nix develop .#web`（Emscripten）。wasm 向けの SDL3、ImGui、FlatBuffers ランタイムは、実装時に CMake でホスト用と wasm 用が同じ版になるよう取得する。Nix のネイティブ `sdl3` を wasm にリンクしない。
* 初期コミットは依存ソースを vendoring しない。

### ディレクトリ

| パス | 役割 |
| :--- | :--- |
| `include/imflatbuffers/` | 公開ヘッダ。名前空間は `imflatbuffers` |
| `src/` | ライブラリ実装。SDL を含めない |
| `samples/sdl3/` | SDL3 メインコールバックのサンプル |
| `schemas/demo.fbs` | サンプル用スキーマ。識別子は `IMFB` |
| `tests/` | ホスト上のラウンドトリップテスト |
| `docs/decisions.md` | この決定記録。結果を変えるにはリーダーの更新が要る |

### 初期バージョンで扱う型

扱う: bool、8〜64 ビットの符号付き・符号なし整数、float、double、enum、string、struct、table、それらの vector、table の入れ子、デフォルト値、ファイル識別子、サイズ接頭辞の有無。

後回し: union、union の vector、FlexBuffers、ImGui のマルチビューポート、ドッキング。deprecated フィールドは表示して編集不可にする。

`schemas/demo.fbs` の `Catalog` / `Item` が、上記のうち union を除く経路をサンプルで見せる契約データである。題材をゲーム固有の世界設定へ広げない。

### サンプルと Web

* サンプルは SDL3 のメインコールバック（`SDL_MAIN_USE_CALLBACKS`、`SDL_AppInit`、`SDL_AppIterate`、`SDL_AppEvent`、`SDL_AppQuit`）で書く。Emscripten ではブロックするメインループを使わない。
* 描画は SDL3 の SDL_Renderer と、ImGui の SDL3 / SDL_Renderer バックエンドを予定する。関数名は実装時に公式ヘッダで確認する。
* ネイティブはパスを指定して `.bfbs` とデータバッファを読み書きする。
* ブラウザは実ディスクへ任意パスで書けない。Emscripten のメモリ FS に置き、編集後バッファのダウンロードと、`.bfbs` / データファイルの選択で読み込む。
* GitHub Pages はスレッド用の COOP/COEP ヘッダを付けられない。wasm はシングルスレッドにする。

### 役割とモデル

実装はこの準備のあと、本リポジトリ上の Orca ワークスペースで進める。

| 役割 | エージェント | モデル | effort | 使うとき |
| :--- | :--- | :--- | :--- | :--- |
| リーダー | Grok | `grok-4.7` | `high` | 仕様の固定、分割、統合、公開判断 |
| 文書 | Antigravity | `gemini-4-carbon` | `high` | README と設計・ロードマップ。決定の言い換えであり、未実装を完成扱いしない |
| コア実装 | Claude | `claude-opus-5-6` | `high` | リフレクション走査、バッファ再構築、ImGui への割り当て。手戻りが続くときだけ `xhigh` |
| サンプル実装 | Claude | `claude-sonnet-5-6` | `high` | SDL3 コールバック、ファイル入出力、Emscripten 結合 |
| 定型の小修正 | Claude | `claude-haiku-5-5` | `low` | 文言、整形、呼び出し側の小さな修正 |
| テストと監査 | Codex | `gpt-6.3-astra` | `high` | 再構築のラウンドトリップ、境界、独立レビュー |
| 通常の補助実装 | Codex | `gpt-6.3-astra` | `medium` | CMake、CI、一般的なテスト追加 |
| 機械的な修正 | Codex | `gpt-6.2-sol` | `low` | 整形や定型の追随 |

## English summary

ImFlatBuffers builds an ImGui editor at runtime from a FlatBuffers binary schema (`.bfbs`) and a data buffer, then writes edits back by constructing a new buffer. In-place growth of strings and vectors is out of scope. The project language is C++20. Original code is MIT. FlatBuffers stays Apache-2.0, Dear ImGui stays MIT, and SDL stays zlib.

This commit is preparation only. The editor, tests, SDL3 sample, Emscripten build, and GitHub Pages deploy are not implemented. The sample will use SDL3 main callbacks and a single-threaded WebAssembly build. Native code loads and saves files by path. The browser demo uses an in-memory filesystem plus download and file selection. `schemas/demo.fbs` is the contract schema (`file_identifier` `IMFB`). Unions, FlexBuffers, docking, and multi-viewport are later work.
