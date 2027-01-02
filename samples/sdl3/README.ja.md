# ImFlatBuffers — SDL3 サンプル (`imfb_sample`)

[English (README.md)](./README.md) | [ライブラリ README](../../README.ja.md)

ウィンドウ非依存の `ImFlatBuffers` コアライブラリを **SDL3**（`release-3.4.22`、`SDL_Renderer`、SDL3 非同期ファイルダイアログ）および **Dear ImGui**（`v1.93.1`、ドッキングなしバックエンド）と組み合わせたネイティブサンプルアプリです。

## ビルドと起動

リポジトリルートで Nix Flake シェル経由で実行します。

```bash
# 既定の Debug プリセット（ライブラリ・テスト・imfb_sample を一括ビルド）
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
./build/debug/samples/sdl3/imfb_sample
```

テスト抜きでサンプル単体、または AddressSanitizer / UndefinedBehaviorSanitizer 付きでビルドする場合:

```bash
# サンプル単体（Debug）
nix develop -c cmake -S . -B build/sample -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/sample
./build/sample/samples/sdl3/imfb_sample

# サンプル単体（ASan + UBSan）
nix develop -c cmake -S . -B build/sample-sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sample-sanitize
./build/sample-sanitize/samples/sdl3/imfb_sample
```

`samples/sdl3/CMakeLists.txt` は `imgui_impl_sdl3.cpp` と `imgui_impl_sdlrenderer3.cpp` を `imfb_sample` だけにコンパイルし（上流バックエンドの警告はルート CMake 側で抑止）、FetchContent で取得した静的ライブラリ `SDL3::SDL3` をリンクします（Nix の `sdl3` はリンクしません）。

## UI の説明

起動すると全画面の ImGui ホストウィンドウ内に 3 つの領域が表示されます。

### ツールバー

| コントロール | 動作 |
| :--- | :--- |
| **Open schema...** | OS のファイルダイアログで `.bfbs` バイナリスキーマを開き、現在の `Size-prefixed` 設定で空のルート文書を作成します（`Document::CreateEmpty`）。 |
| **Open data...** | データバッファ（`.bin` または `*`）を開き、**現在開いているスキーマ**に対して検証・読み込みします（`Document::Load`）。 |
| **Save schema...** | 現在のスキーマバイト列（`Document::SchemaBytes()`）をファイルへ保存します。 |
| **Save data...** | 現在のバッファを再構築・検証し（`(required)` フィールド欠落を防止）、`Document::BaselineBytes()` をファイルへ保存します。 |
| **Size-prefixed (next open)** | 次に **Open schema...** / **Open data...** で開くときの `LoadOptions::SizePrefixed` を指定します（自動判定しません）。 |
| **Rebuild** | その場で手動の `Document::RebuildAndCommit()` を実行します。 |
| **Revert** | 未コミットの編集を `Document::Revert()` で破棄します。`IsDirty()` が真のとき（再構築失敗中など）のみ有効になります。 |

ファイルダイアログが表示待ち・要求キュー中の間は、Open / Save の 4 ボタンはすべて無効化されます。

### ステータス表示

次を表示します。

* `dirty: yes/no` — 未コミット編集の有無
* `<N> bytes` — 現在の基準バッファサイズ
* `size prefix: yes/no` — 現在の文書が 32 ビットサイズ接頭辞付きかどうか
* 直近のファイル操作結果（`Opened ...` / `Saved ...`）
* 再構築エラー（成功または Revert まで表示を継続）
* ダイアログ／読み込み／保存／編集エラー（**Dismiss** ボタンで消去可能）

### フィールド編集ツリー

スクロール可能な子領域内で `ImFlatBuffers::Draw(*document_)` が描画します。

* **設定状態（absent / present）:** `absent` のフィールドには `(absent)` とスキーマ既定値、および **Set** ボタンが表示されます。`present` には **Clear** ボタンが表示されます（`(required)` フィールドには Clear なし）。`table`・`string`・`vector` は常に **Set** / **Clear** の両方を表示し、効果のない側を無効化します。
* **型ごとのウィジェット:** `Checkbox`（`bool`）、`InputScalar`（8〜64 ビット符号付き／符号なし整数、`float`、`double`）、`BeginCombo`（`enum`）、`InputText`（`string`）、開閉可能な `TreeNodeEx`（`struct`、`table`、入れ子テーブル）。
* **ベクタ:** 要素ごとの行に加えて、追加・削除・隣接交換の操作を表示します。
* **`deprecated` フィールド:** `BeginDisabled` / `EndDisabled` で読み取り専用表示され、**Set** / **Clear** は表示されません。再構築時、`present` な値はそのまま写され、`absent` は出力されません。

## 起動時データと確認用スキーマ

ビルド時に `schemas/demo.fbs` が `demo.bfbs` へ変換され、`embed_bfbs.cmake` によって実行ファイルへ埋め込まれるため、カレントディレクトリに依存せず起動できます。

起動直後に `App::create_demo_document()` が公開 API だけで初期 `Catalog` 文書を構築して `RebuildAndCommit()` します。

* `title` = `"Demo"`、`revision` = `1`（スキーマ既定 `0` と異なる `present`）
* `items` 長さ 1: `id` = `1`、`name` = `"Item"`、`kind` = `Tool`、`enabled` = `true`、`quantity` = `1`、`position` = `(0, 0)`（`present`）、`tags` = `["demo"]`
* `items[0].score` と `items[0].children` は **`absent`** のまま
* `file_identifier`: `IMFB`、サイズ接頭辞なし

さらに `schemas/` 配下の全スキーマが `build/<preset>/samples/sdl3/schemas/` に生成され、**Open schema...** からすぐ切り替えて確認できます。

| ファイル | `root_type` / 識別子 | 確認できる内容 |
| :--- | :--- | :--- |
| `demo.bfbs` | `Catalog` / `IMFB` | 起動時データ、`struct Vec2`、`[string]`、再帰入れ子 `[Item]` |
| `scalars.bfbs` | `ScalarSample` / `SCLR` | 全スカラー幅（`bool`、`byte`〜`ulong`、`float`、`double`）、符号付き `enum`、`[int]`、`[float]`、既定値 |
| `notes.bfbs` | `Notebook` / `NOTE` | `(required)`、`(deprecated)`、`struct Date`、`enum Priority`、入れ子テーブル |
| `settings.bfbs` | `Settings` / なし | `file_identifier` なしスキーマ、`struct Color`（`ubyte`）、入れ子 `Window`、`[string]` |
| `unsupported_union.bfbs` | `Envelope` / なし | `union` を含む未対応スキーマ（`ImFbErrorCode_UnsupportedType` 表示）の確認 |

※ `flatc 25.12.19` では `INT64_MAX` を超える `ulong` 既定値が `.bfbs` に `0` で書かれる制約があるため、`scalars.fbs` の既定値は `int64_t` 範囲内に留めています。

## SDL3 連携の解説

### メインコールバック構成（`main.cpp`）

`<SDL3/SDL_main.h>` より前に `SDL_MAIN_USE_CALLBACKS 1` を定義し、`main()` やブロッキングループを持たずに 4 つのコールバックで動作します。

* `SDL_AppInit`: SDL video 初期化、`SDL_Window` / `SDL_Renderer` 作成（HiDPI スケーリング、VSync 有効）、Dear ImGui コンテキスト生成（`IniFilename = nullptr`、ドッキング・マルチビューポート無効）、`ImGui_ImplSDL3_InitForSDLRenderer` および `ImGui_ImplSDLRenderer3_Init` の初期化。
* `SDL_AppEvent`: イベントを `ImGui_ImplSDL3_ProcessEvent` へ渡し、終了／ウィンドウ閉じる要求を処理。
* `SDL_AppIterate`: 最小化中は描画をスキップし、1 フレーム分の ImGui + `SDL_Renderer` 描画を実行した**後**に待機中のファイルダイアログを開きます。
* `SDL_AppQuit`: ImGui バックエンド、コンテキスト、レンダラ、ウィンドウを順に解放。

### 非同期ファイルダイアログと再入防止（`file_dialogs.hpp` / `file_dialogs.cpp` / `main.cpp`）

* **スレッド境界:** `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog`（`allow_many = false`、静的領域の `bfbs`/`*`・`bin`/`*` フィルタ）のコールバックは別スレッドで呼ばれることがあります。コールバック内ではミューテックス保護された `std::shared_ptr<Inbox>` に文字列だけを受け渡し（ダイアログ表示中に終了しても安全）、ファイル I/O（`SDL_LoadFile` / `SDL_SaveFile`）と `Document` 操作はすべてメインスレッド（`App::update()`）だけで行います。
* **ImGui フレーム外での遅延起動:** `ImGui::NewFrame()`〜`ImGui::Render()` の途中で macOS の AppKit シート（`beginSheetModalForWindow:`）を開くと、アニメーション中のネストしたランループから SDL3 の Cocoa ライブ・リサイズタイマー経由で `SDL_AppIterate()` が再入呼び出しされ、`ImGui::ErrorCheckNewFrameSanityChecks()` で `SIGABRT` が発生します。本サンプルでは次の 3 段階で防いでいます。
  1. ツールバー押下時は `requested_dialog_` に種別を記録するだけにする。
  2. `SDL_AppIterate()` が `ImGui::Render()` と `SDL_RenderPresent()` の**後**に `App::present_pending_dialog(host->window)` を呼ぶ。
  3. `Host::in_iterate` と RAII の `IterateGuard` により、外側フレーム実行中の再入 `SDL_AppIterate()` を安全にスキップする。

### 自動再構築と保存時ガード（`app.cpp`）

* `App::update()` の末尾で `document_->IsDirty()` なら自動的に `RebuildAndCommit()` を実行します。通常は同じフレーム内でコミットされるため、`Revert` は再構築が失敗している間だけ有効になります。
* `(required)` フィールドを持つスキーマで `Document::CreateEmpty()` を呼ぶと欠落状態のまま文書が生成されるため、**Save data...** では書き込み前に `Document::Rebuild()` で再読み込み可能性を検証し、不正なファイルの保存を防ぎます。

## WebAssembly（Emscripten）ビルド

`nix develop .#web` で、ネイティブと同じ `cmake/imfb_dependencies.cmake` のタグを使い、**シングルスレッド WebAssembly**（COOP/COEP ヘッダ不要）としてビルドできます。

```bash
nix develop .#web -c emcmake cmake -S . -B build/web -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop .#web -c cmake --build build/web
python3 -m http.server 8765 --bind 127.0.0.1 --directory build/web/samples/sdl3
```

* `samples/sdl3/shell.html` を使い、`index.html`、`index.js`、`index.wasm`（約 1.6 MB）、`index.data`（5 つの確認用 `.bfbs` を `MEMFS` の `/schemas/` へプリロード）、およびビルド時自動生成の `THIRD_PARTY_LICENSES.txt`（`samples/sdl3/collect_licenses.cmake` が ImFlatBuffers・FlatBuffers・Dear ImGui＋埋め込み ProggyClean/ProggyForever フォント・SDL3＋同梱 `yuv2rgb`・Emscripten ランタイム・musl libc を収録、右下の **Licenses** リンクから閲覧可能）を出力します。
* **Load sample schema...** ドロップダウンで `demo.bfbs` / `scalars.bfbs` / `notes.bfbs` / `settings.bfbs` / `unsupported_union.bfbs` を即切り替えられます。
* **Open schema...** / **Open data...** は `<input type="file">` 経由で `MEMFS` へ取り込み（アップロード元ファイル名を保持、再クリック時の旧要求破棄で固着を防止、信頼済みデモ入力の誤選択防止として 16 MiB 上限ガード付き）、**Save schema...** / **Save data...** は Blob ダウンロード（`Download started: ...` 表示）で書き出します。
* 統合 CI および GitHub Pages 配信は [`.github/workflows/ci.yml`](../../.github/workflows/ci.yml) に一本化されています（`main` で Linux `debug`/`sanitize`/`release`・`Web`・`gitleaks` が全成功した場合のみ `https://remyroez.github.io/imflatbuffers/` へデプロイ）。

## 検証状況と今後の範囲

* **確認済み:**
  * macOS（arm64、Nix Flake `default` シェル）— `debug` / `sanitize` / `release` ビルド、対話編集、同梱スキーマ・データの Open / Save 動作確認。
  * Linux（x86_64、GitHub Actions CI）— `debug` / `sanitize` / `release` ビルド・リンク、シングルスレッド Emscripten ビルド（`THIRD_PARTY_LICENSES.txt` + `wasm-opt`）、GitHub Pages 実配信（`https://remyroez.github.io/imflatbuffers/`）。
  * デスクトップ Web ブラウザ（2027-01-02、1 ブラウザ手動確認）— Open schema / Open data、キャンセル復帰、Save data / Save schema、無編集再保存のバイト一致、`Size-prefixed`、`notes.bfbs` 必須ガード、`Licenses` リンク、コンソールエラー 0 件。
* **未確認:** Windows、確認済み以外のデスクトップブラウザ（Firefox / Safari 等）、およびモバイルブラウザ。
