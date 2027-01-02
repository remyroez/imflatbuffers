# ImFlatBuffers — Agent Instructions

このリポジトリは、FlatBuffers のバイナリスキーマ（`.bfbs`）とデータバッファから Dear ImGui の編集 UI を実行時に組み立て、編集結果を新しいバッファとして書き戻す C++20 ライブラリ **ImFlatBuffers**（および SDL3 / WebAssembly サンプル）の開発プロジェクトです。

## 会話開始時の必須ルール

1. まず次を読み、確定事項と実装状況を把握してから作業すること。
   * `docs/decisions.md` — 現行の確定事項。決定の変更はオーナー確認のうえこのファイルを更新する。
   * `include/imflatbuffers.h` — 公開 API の正（単一ヘッダ、`namespace ImFlatBuffers`）。
   * `README.md` / `README.ja.md` — 利用者向け概要。
   * `docs/architecture.md` — 設計。
2. ドキュメントより、ソース、CMake、ビルド、テストの結果を正として扱う。未実装の機能を実装済みと書かない。
3. Orca の選択式質問は 1 回あたり最大 4 問までとする。質問カードを出すターンでは前置きの長文を出さず、カードを直接出す。

## アーキテクチャ制約

1. ライブラリ（`include/imflatbuffers.h` と `src/`）は C++20 とし、SDL に依存しない。ウィンドウ、イベントループ、実ファイルダイアログ、Emscripten 結合は `samples/sdl3/` に置く。
2. スキーマ入力の正は実行時の `.bfbs` とデータバッファである。`flatc` が生成する C++ オブジェクト API を、未知スキーマを開く前提にしない。
3. 編集はリフレクションを読んで新しい `FlatBufferBuilder` でバッファを作る。サイズが変わるフィールドをその場で延ばさない。
4. サンプルは SDL3 メインコールバックを使い、Emscripten でも同じ入口にする。wasm はシングルスレッド。ブラウザでは任意パスへの書き込みを前提にしない。
5. 自作コードは MIT。依存のライセンス表記を消したり、依存ソースを MIT へ再許諾したりしない。Web / Pages 配布時は `THIRD_PARTY_LICENSES.txt` を自動生成して同梱する。
6. 型範囲、後回し項目、依存コミット SHA、デモ用 `schemas/demo.fbs` は `docs/decisions.md` に従う。

## Orca オーケストレーション

| 役割 | エージェント | `--agent` | 主な責務 |
| :--- | :--- | :--- | :--- |
| リーダー・指揮 | Grok または Antigravity（Gemini） | `grok` / `antigravity` | 利用者との仕様調整、決定の更新、タスク分割、ワーカーの起動と統合、公開判断 |
| 文書 | Antigravity（Gemini） | `antigravity` | 日英の README、設計、ロードマップ、仕様整合。決定の範囲を超えて仕様を増やさない |
| メイン実装 | Claude Code | `claude` | リフレクション走査、バッファ再構築、ImGui 割り当て、SDL3 サンプル、Emscripten 結合 |
| 補助実装・テスト・監査 | Codex | `codex` | ラウンドトリップテスト、境界とサニタイザ、CMake / CI / Pages の補助、独立レビュー |

モデルと effort は `docs/decisions.md` の表を使う。`--model` を渡すときは、そのエージェントが持つ ID だけを使う。コアの再構築で手戻りが続くときだけ Claude を `claude-opus-5-6` の `xhigh` へ上げる。最初から `max` や `ultra` を標準にしない。

ワーカーは worktree を分け、指定されたファイル以外を編集しない。完了報告には、変更ファイル、実行した検証、未検証の点、残作業を書く。リモートへの push と `main` への統合は、利用者の依頼範囲だと確認した場合だけ行う。

## 技術・セキュリティ

1. ツールチェーン（CMake、Ninja、`flatc`、ネイティブ開発ライブラリ、`libxcb`、`gitleaks`、Emscripten）は `flake.nix` で揃える。同じランタイムを `mise.toml` に重複記載しない。
2. コンパイル対象を変えたら `debug` と `sanitize`（必要に応じ `release` と `.#web`）を `-Werror` で通し、`ctest --no-tests=error` で全テスト合格を確認する。
3. API や決定を変えたら、同じ区切りで `docs/decisions.md` と利用者向け文書を更新する。
4. 秘密情報をコミットもチャット出力もしない。公開前に `nix develop -c gitleaks detect --source . --redact --no-banner` を実行する。
5. 利用者への説明は日本語で簡潔に書く。

## ビルドとテストの確認

```bash
# ネイティブ（debug / sanitize / release プリセットはテスト・サンプルとも ON）
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
nix develop -c ctest --preset debug --no-tests=error --output-on-failure

nix develop -c cmake --preset sanitize
nix develop -c cmake --build --preset sanitize
nix develop -c ctest --preset sanitize --no-tests=error --output-on-failure

# WebAssembly（シングルスレッド）
nix develop .#web -c emcmake cmake -S . -B build/web -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop .#web -c cmake --build build/web
```
