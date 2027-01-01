# ImFlatBuffers — 確定事項

English summary follows the Japanese section. This file is the leader's locked brief. Narrative documents must follow it and must not describe unimplemented code as if it already exists.

Where this file and `docs/m1-m3-plan.md` disagree, this file wins. The plan file is the normative M1–M3 contract for API signatures, CMake pins, worker ownership, and verification commands.

最終更新: 2027-01-01（M1〜M3 の設計を固定。実装はまだ無い）

## 状態

準備ツリーのままである。リフレクション編集ライブラリ、テスト、SDL3 サンプル、Emscripten ビルド、GitHub Pages への配信は未実装。現在ビルドできるのは C++20 のインターフェースライブラリと `imflatbuffers::version_string()` だけである。

この更新は M1〜M3 の設計確定であり、ソースと CMake は変えていない。`IMFB_BUILD_TESTS=ON` と `IMFB_BUILD_SAMPLE=ON` は、今も CMake がエラーにする。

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
5. **到達範囲（2027-01-01）:** M1〜M3。コアライブラリ、ホストテスト、ネイティブ SDL3 サンプル。Emscripten / GitHub Pages（M4）は今回の実装スコープ外。CMake の依存取得は、後の M4 がホストと同じタグを FetchContent できる形に分ける。
6. **依存とテスト:** FlatBuffers、Dear ImGui、SDL3 は FetchContent の固定タグで取る。テストランナーは gtest / Catch2 / doctest を使わない自前の C++20 ランナーとする。
7. **SDL3 サンプルの初期データとファイル入出力:** 起動時に `schemas/demo.fbs`（`Catalog` / `Item`、`file_identifier "IMFB"`）から作った初期バッファをメモリ上に置き、すぐ編集できる。`.bfbs` とデータバッファの読み書きは SDL3 標準ファイルダイアログ（`SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog`）で行う。
8. **統合と push:** 実装は各 worktree にコミットしてよい。`main` への統合と `origin` への push は、その直前にオーナーが確認するまで禁止。
9. **再構築:** 編集があったフレームの末尾で自動再構築する。dirty 表示と手動 Rebuild ボタンも置く。インプレース延長は禁止し、毎回 `flatbuffers::FlatBufferBuilder` で新しいバッファを作る。
10. **未設定とデフォルト:** absent とデフォルト値を表示上区別する。`table` / `string` / `vector` は設定とクリアができる。`deprecated` フィールドは表示のみで、編集できない。
11. **後回し（変更しない）:** `union`、`union` の `vector`、FlexBuffers、ImGui のドッキング、マルチビューポート。
12. 統合済みの `docs-initial` worktree はオーケストレーターが削除済み。再作成しない。

## リーダーが固定した範囲

### 言語と構成

* ライブラリもサンプルも C++20。`CMAKE_CXX_EXTENSIONS` は OFF。
* ウィンドウ、イベントループ、ファイルダイアログはサンプルだけが持つ。`include/imflatbuffers/` と `src/` は SDL を include しない。
* ネイティブ開発環境は Nix Flake（`direnv` の `use flake`、または `nix develop`）。ホストの Homebrew へ開発ライブラリを入れない。
* Web 用ツールチェーンは `nix develop .#web`（Emscripten）。M4 まで wasm 用のビルドは足さない。依存タグはホストと wasm で同じにする余地を `cmake/imfb_dependencies.cmake` に残す。Nix のネイティブ `sdl3` をリンクしない。リンクする SDL は FetchContent の成果物だけである。
* 依存ソースは vendoring しない。FetchContent の展開先に上流の LICENSE を残し、リポジトリの MIT へ混ぜない。

### ディレクトリ

| パス | 役割 |
| :--- | :--- |
| `include/imflatbuffers/` | 公開ヘッダ。名前空間は `imflatbuffers` |
| `src/` | ライブラリ実装。SDL を含めない |
| `samples/sdl3/` | SDL3 メインコールバックのネイティブサンプル |
| `schemas/demo.fbs` | サンプル用スキーマ。識別子は `IMFB`。M1〜M3 では変更しない |
| `tests/` | ホスト上のラウンドトリップテストと、網羅用スキーマ |
| `docs/decisions.md` | この決定記録。結果を変えるにはリーダーの更新が要る |
| `docs/m1-m3-plan.md` | M1〜M3 の API・CMake・所有権・検証コマンド。リーダー以外は変えない |
| `cmake/imfb_dependencies.cmake` | FetchContent のピン。コア担当が追加する |

### 初期バージョンで扱う型

扱う: bool、8〜64 ビットの符号付き・符号なし整数、float、double、enum、string、struct、table、それらの vector、table の入れ子、デフォルト値、ファイル識別子、サイズ接頭辞の有無。

後回し: union、union の vector、FlexBuffers、固定長 array、ImGui のマルチビューポート、ドッキング。スキーマに union / union の vector / 固定長 array が含まれるときは `load` / `create_empty` が `ErrorCode::UnsupportedType` で失敗する。部分的には開かない。

`deprecated` フィールドは読み取り専用で表示する。再構築では、入力に存在した deprecated 値を変えずに写す。存在しなかった deprecated は書かない。UI から設定・クリア・変更はできない。

`schemas/demo.fbs` の `Catalog` / `Item` が、上記のうち union を除く経路をサンプルで見せる契約データである。題材をゲーム固有の世界設定へ広げない。demo に無い整数幅、double、deprecated、サイズ接頭辞、不正バッファは `tests/` が担う。

### サンプルと Web

* サンプルは SDL3 のメインコールバック（`SDL_MAIN_USE_CALLBACKS`、`SDL_AppInit`、`SDL_AppIterate`、`SDL_AppEvent`、`SDL_AppQuit`）で書く。ブロックするメインループは書かない。
* 描画は SDL3 の `SDL_Renderer` と、Dear ImGui `v1.93.1` の `backends/imgui_impl_sdl3.h` および `backends/imgui_impl_sdlrenderer3.h` を使う。次の宣言は 2027-01-01 にそのタグのヘッダで確認済みである。`ImGui_ImplSDL3_InitForSDLRenderer(SDL_Window*, SDL_Renderer*)`、`ImGui_ImplSDL3_ProcessEvent(const SDL_Event*)`、`ImGui_ImplSDL3_NewFrame`、`ImGui_ImplSDL3_Shutdown`、`ImGui_ImplSDLRenderer3_Init(SDL_Renderer*)`、`ImGui_ImplSDLRenderer3_NewFrame`、`ImGui_ImplSDLRenderer3_RenderDrawData(ImDrawData*, SDL_Renderer*)`、`ImGui_ImplSDLRenderer3_Shutdown`。
* ファイルダイアログは非同期である。コールバックは別スレッドのことがある。パスを受け取ったあと、ファイルの読み書きと `Document` の操作は SDL のメインスレッドだけで行う。
* M4 のブラウザは実ディスクへ任意パスで書けない。今回のサンプルに Emscripten 分岐は入れない。
* GitHub Pages はスレッド用の COOP/COEP ヘッダを付けられない。wasm をやるときはシングルスレッドにする。

### FetchContent の固定タグ

2027-01-01 に `git ls-remote --tags` で存在を確認した。FetchContent にはタグ名を渡す。注釈タグの `ls-remote` はタグオブジェクトを示すので、コミットは `^{}` で剥がした値を記す。

| 依存 | タグ | 確認したコミット | ライセンス | 理由 |
| :--- | :--- | :--- | :--- | :--- |
| FlatBuffers | `v25.12.19` | `7e163021e59cca4f8e1e35a7c828b5c6b7915953` | Apache-2.0 | この環境の `flatc version 25.12.19` と同一。`include/flatbuffers/base.h` の `FLATBUFFERS_VERSION_*` は 25 / 12 / 19 |
| Dear ImGui | `v1.93.1` | `1ddd7ee13d12cf2663ca175141e38398fab39711` | MIT | ドッキングなしの最新タグ。`v1.93.1-docking` は使わない |
| SDL | `release-3.4.22` | `4efb4a0d95e8187a77f2574d197e6843e483c5bf` | zlib | `pkg-config --modversion sdl3` が `3.4.22`。ダイアログ API はこのタグの `include/SDL3/SDL_dialog.h` にある |

上流の最新 FlatBuffers は `v26.12.11`（剥がしたコミット `2dd7856f43061de02fae4f41470149fe108dd1b8`、2026-12-12）である。M1〜M3 では使わない。Nix の `flatc` が 25.12.19 のままでは、`.bfbs` とランタイムの世代がずれる。上げるときは flake の `flatc` と FetchContent を同じ決定で同時に上げる。

再確認コマンド:

```bash
git ls-remote --tags https://github.com/google/flatbuffers.git 'v25.12.19' 'v25.12.19^{}'
git ls-remote --tags https://github.com/ocornut/imgui.git 'v1.93.1'
git ls-remote --tags https://github.com/libsdl-org/SDL.git 'release-3.4.22'
nix develop -c flatc --version
```

`find_package` で Nix やシステムの FlatBuffers / ImGui / SDL をリンクしない。configure 時に `flatc --version` が `25.12.19` を含まなければ失敗させる。

### 公開 API の要点

詳細なシグネチャ、パス文法、エラー時に状態を変えないこと、検証コマンドは `docs/m1-m3-plan.md` が正である。要点だけをここに固定する。

* 公開ヘッダは ImGui 準拠の単一ヘッダ `include/imflatbuffers.h`（旧 5 つの `.hpp` から統合）。名前空間は `ImFlatBuffers`。内部ヘッダは `src/` に置く。
* 列挙型は ImGui 準拠の `enum ImFbXxx_` + `using ImFbXxx = ImFbXxx_;`（例: `ImFbErrorCode_InvalidSchema`、`ImFbPresence_Present`、`ImFbFieldKind_String`）。関数・メソッド・フィールド名は PascalCase（例: `Document::Load`、`Document::RebuildAndCommit`、`Draw`、`VersionString`）。
* `include/imflatbuffers.h` は FlatBuffers・ImGui・SDL のヘッダを公開インターフェースに出さない（`Draw(Document&)` も ImGui 型を引数・戻り値に持たない）。
* エラーは例外ではなく `Result<T>` と `ErrorCode`。公開 API から例外を出さない。
* `Document::load` と `Document::create_empty` が入口。サイズ接頭辞の有無は `LoadOptions::size_prefixed` で呼び出し側が指定する。自動判定はしない。
* 編集 API は ImGui 無しでテストから呼べる。描画は `draw(Document&)` が同じ setter を使う。
* absent と、present かつ値がデフォルト、を再構築後も区別する。`FlatBufferBuilder::ForceDefaults(true)` を使い、absent なフィールドは `AddElement` / `AddOffset` しない。この関数は `v25.12.19` の `flatbuffer_builder.h` で確認済み。
* `rebuild()` は新しいビルダーだけでバッファを作り、dirty を消さない。`rebuild_and_commit()` が成功したときだけ基準バッファを置き換え、dirty を消す。失敗時は文書も dirty もそのまま。
* `draw` は `ImGui::NewFrame` やウィンドウの `Begin` / `End` を呼ばない。ImGui コンテキストが無ければ `NoImGuiContext`。SDL 型を引数に取らない。
* dirty 表示と Rebuild ボタンはサンプルの UI である。フレーム末尾の自動再構築もサンプルが `dirty()` を見て `rebuild_and_commit()` を呼ぶ。

### ビルド

* ターゲット `imflatbuffers` は、ソースが入った時点で INTERFACE から STATIC へ変える。公開インクルードは `include/`。
* 自作ターゲットにだけ `-Wall -Wextra -Wpedantic` と、`IMFB_WARNINGS_AS_ERRORS` のときの `-Werror` を付ける。依存ターゲットには `-Werror` を付けない。
* `IMFB_ENABLE_SANITIZERS` は AddressSanitizer と UndefinedBehaviorSanitizer を、`imflatbuffers`、テスト、サンプル、FetchContent した `flatbuffers` 静的ライブラリに付ける。
* `IMFB_BUILD_TESTS` は `tests/CMakeLists.txt` があるときだけ `add_subdirectory(tests)`。`IMFB_BUILD_SAMPLE` は `samples/sdl3/CMakeLists.txt` があるときだけ足す。無い状態で ON にしたら、予約メッセージではなく「ファイルが無い」と失敗させる。
* プリセット `debug` / `sanitize` / `release` の `IMFB_BUILD_TESTS` と `IMFB_BUILD_SAMPLE` は、テストとサンプルが同じツリーに入るまで OFF のまま。ON への切り替えはリーダーの統合手順であり、各ワーカーはプリセットを ON にしない。
* FlatBuffers の CMake オプションは、テスト・flatc・flathash・shared・install・strict・benchmarks・grpc を切り、`FLATBUFFERS_LIBCXX_WITH_CLANG` は OFF（既定の ON は Apple Clang に libc++ を強制する）。ライブラリ自体は ON。
* SDL はサンプルをビルドするときだけ取得する。`SDL_SHARED=OFF`、`SDL_STATIC=ON`、`SDL_DIALOG=ON`、テストと例と install は OFF。リンク先は `SDL3::SDL3`。
* ImGui は `v1.93.1` の `imgui.cpp`、`imgui_draw.cpp`、`imgui_tables.cpp`、`imgui_widgets.cpp`、`misc/cpp/imgui_stdlib.cpp` だけを `imfb_imgui` としてコンパイルする。`IMGUI_ENABLE_DOCKING` は定義しない。SDL バックエンドの cpp はサンプルだけがコンパイルする。

### M1〜M3 の担当とファイル所有権

モデル ID は、そのエージェントが実際に受け付けるものだけを使う。

| 順 | 役割 | エージェント | モデル / effort | 編集してよいパス | 編集してはいけないパス |
| :--- | :--- | :--- | :--- | :--- | :--- |
| 1 | コア | Claude | `claude-opus-5-6` / `high` | `CMakeLists.txt`、`CMakePresets.json`、`cmake/`、`include/imflatbuffers/`、`src/` | `tests/`、`samples/`、`docs/`、`README.md`、`README.ja.md`、`CHANGELOG.md`、`schemas/`、`flake.nix`、`AGENTS.md` |
| 2（1 とファイルは衝突しない。ビルド検証は 1 の成果が要る） | テスト | Codex | `gpt-6.3-astra` / `high` | `tests/` | 上記以外のすべて |
| 2（テストと並列） | SDL3 サンプル | Claude | `claude-sonnet-5-6` / `high` | `samples/sdl3/` | 上記以外のすべて |
| 3（1〜2 が一つのツリーで検証できたあと。編集なし） | 監査 | Codex | `gpt-6.3-astra` / `high` | なし | すべて |
| 3（監査と並列。実装された事実だけを書く） | 日英の文書 | Antigravity | 下記 | `README.md`、`README.ja.md`、`docs/architecture.md`、`docs/roadmap.md`、`CHANGELOG.md` | `docs/decisions.md`、`docs/m1-m3-plan.md`、ソース、CMake |

文書担当について、このマイルストーンの指示名は `Gemini Neon High` である。既存表のモデル ID は `gemini-4-carbon` である。オーケストレーターは Antigravity が受け付ける ID を使い、第三の ID を作らない。`Gemini Neon High` が選択できないときは `gemini-4-carbon` / `high` を使い、置き換えたことを完了報告に書く。

コアの再構築で手戻りが続くときだけ、コアを `claude-opus-5-6` の `xhigh` へ上げる。`max` と `ultra` は標準にしない。

どのワーカーも `main` へマージせず、`origin` へ push しない。API が足りないときは相手のディレクトリを編集せず、リーダーに戻す。

### 役割とモデル（恒常）

| 役割 | エージェント | モデル | effort | 使うとき |
| :--- | :--- | :--- | :--- | :--- |
| リーダー | Grok | `grok-4.7` | `high` | 仕様の固定、分割、統合、公開判断 |
| 文書 | Antigravity | `gemini-4-carbon` | `high` | README と設計・ロードマップ。上の M1〜M3 表が優先 |
| コア実装 | Claude | `claude-opus-5-6` | `high` | リフレクション走査、バッファ再構築、ImGui への割り当て。手戻りが続くときだけ `xhigh` |
| サンプル実装 | Claude | `claude-sonnet-5-6` | `high` | SDL3 コールバックとファイルダイアログ。M4 の Emscripten は今回やらない |
| 定型の小修正 | Claude | `claude-haiku-5-5` | `low` | 文言、整形、呼び出し側の小さな修正 |
| テストと監査 | Codex | `gpt-6.3-astra` | `high` | 再構築のラウンドトリップ、境界、独立レビュー |
| 通常の補助実装 | Codex | `gpt-6.3-astra` | `medium` | CMake、CI、一般的なテスト追加 |
| 機械的な修正 | Codex | `gpt-6.2-sol` | `low` | 整形や定型の追随 |

### 未確定とリスク

1. FlatBuffers `v26.12.11` には verifier の修正がある。M1〜M3 は Nix の `flatc` に合わせて `v25.12.19` に据え置く。上げるかはオーナー判断。
2. Flake はコンパイラを固定していない。2027-01-01 の `nix develop -c c++ --version` は `/usr/bin/c++` の `clang version 23.1.7` だった。別の機械では別の clang になり得る。
3. 環境の CMake は 4.5.1。FlatBuffers `v25.12.19` の `cmake_minimum_required` は `3.8...3.25.2`、SDL `release-3.4.22` は `3.16...4.4`。コア担当が configure できることを検証する。ポリシー下限の回避が必要なら、上流をフォークせず、回避内容を完了報告に書く。
4. GUI の起動確認は自動ゲートにしない。サンプルの完了条件はリンクまでである。
5. プリセットを ON にするタイミングはリーダーの統合時である。それより前に ON にすると、相手の worktree が無い状態でビルドが失敗する。

## English summary

ImFlatBuffers builds an ImGui editor at runtime from a FlatBuffers binary schema (`.bfbs`) and a data buffer, then writes edits back by constructing a new buffer. In-place growth of strings and vectors is out of scope. The project language is C++20. Original code is MIT. FlatBuffers stays Apache-2.0, Dear ImGui stays MIT, and SDL stays zlib. Dependencies are fetched, not vendored, and are not relicensed.

This commit locks the M1–M3 design only. The editor, tests, SDL3 sample, Emscripten build, and GitHub Pages deploy are still not implemented. M4 is out of this implementation scope. The native sample uses SDL3 main callbacks, an in-memory `Catalog` / `Item` buffer at startup (`file_identifier` `IMFB`), and `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog`. Edits rebuild automatically at end of frame via a new `FlatBufferBuilder`, with a dirty flag and a manual Rebuild button. Absent values stay distinct from present defaults. `table`, `string`, and `vector` can be set and cleared. `deprecated` fields are displayed, copied through on rebuild, and are not editable. Unions, vectors of unions, fixed-length arrays, FlexBuffers, docking, and multi-viewport are rejected or deferred as specified above.

FetchContent tags, verified with `git ls-remote` on 2027-01-01: FlatBuffers `v25.12.19` (same as Nix `flatc` 25.12.19, not the newer `v26.12.11`), Dear ImGui `v1.93.1` (not the docking tag), SDL `release-3.4.22` (same as Nix `sdl3` 3.4.22). Do not link the Nix copies. `docs/m1-m3-plan.md` is the worker contract for signatures, file ownership, and commands. Workers may commit on their own branches. Merging to `main` and pushing to `origin` wait for the owner.
