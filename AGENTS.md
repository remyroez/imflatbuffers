# ImFlatBuffers — Agent Instructions

このリポジトリは、FlatBuffers のバイナリスキーマとデータバッファから ImGui の編集 UI を実行時に組み立て、編集結果を新しいバッファとして書き戻す C++20 ライブラリ **ImFlatBuffers** の開発プロジェクトです。

## 会話開始時の必須ルール

1. まず次を読み、確定事項と実装状況を把握してから作業すること。
   * `docs/decisions.md` — リーダーが固定した決定。結果の変更はリーダー経由でこのファイルを更新する。
   * `README.md` / `README.ja.md` — 利用者向け概要（文書担当が作成した後）。
   * `docs/architecture.md` — 設計（文書担当が作成した後）。
2. ドキュメントより、ソース、CMake、ビルド、テストの結果を正として扱う。未実装の機能を実装済みと書かない。
3. Orca の選択式質問は 1 回あたり最大 4 問までとする。質問カードを出すターンでは前置きの長文を出さず、カードを直接出す。

## アーキテクチャ制約

1. ライブラリ（`include/imflatbuffers.h` と `src/`）は C++20 とし、SDL に依存しない。ウィンドウ、イベントループ、実ファイルダイアログは `samples/sdl3/` に置く。
2. スキーマ入力の正は実行時の `.bfbs` とデータバッファである。`flatc` が生成する C++ オブジェクト API を、未知スキーマを開く前提にしない。
3. 編集はリフレクションを読んで `FlatBufferBuilder` で新しいバッファを作る。サイズが変わるフィールドをその場で延ばさない。
4. サンプルは SDL3 メインコールバックを使い、Emscripten でも同じ入口にする。wasm はシングルスレッド。ブラウザでは任意パスへの書き込みを前提にしない。
5. 自作コードは MIT。依存のライセンス表記を消したり、依存ソースを MIT へ再許諾したりしない。
6. 初期バージョンの型範囲、後回し項目、デモ用 `schemas/demo.fbs` は `docs/decisions.md` に従う。

## Orca オーケストレーション

| 役割 | エージェント | `--agent` | 主な責務 |
| :--- | :--- | :--- | :--- |
| リーダー | Grok | `grok` | 利用者との仕様調整、決定の更新、タスク分割、ワーカーの起動と統合、公開判断 |
| 文書 | Antigravity（Gemini） | `antigravity` | 日英の README、設計、ロードマップ。決定の範囲を超えて仕様を増やさない |
| メイン実装 | Claude Code | `claude` | リフレクション走査、バッファ再構築、ImGui 割り当て、SDL3 サンプル、Emscripten 結合 |
| 補助実装・テスト・監査 | Codex | `codex` | ラウンドトリップテスト、境界とサニタイザ、CMake / CI / Pages の補助、独立レビュー |

モデルと effort は `docs/decisions.md` の表を使う。`--model` を渡すときは、そのエージェントが持つ ID だけを使う。コアの再構築で手戻りが続くときだけ Claude を `claude-opus-5-6` の `xhigh` へ上げる。最初から `max` や `ultra` を標準にしない。

ワーカーは worktree を分け、指定されたファイル以外を編集しない。完了報告には、変更ファイル、実行した検証、未検証の点、残作業を書く。リモートへの push は、リーダーが利用者の依頼範囲だと確認した場合だけ行う。

## 技術・セキュリティ

1. コンパイラ、CMake、Ninja、`flatc`、ネイティブ SDL3、Emscripten は Flake で揃える。同じランタイムを `mise.toml` に重複記載しない。
2. コンパイル対象を変えたら `debug` と、ソースがある場合は `sanitize` を `-Werror` で通す。準備ツリーではテストとサンプルのオプションは OFF のままである。ソースを追加するコミットで、該当オプションを ON にできるよう CMake を更新する。
3. API や決定を変えたら、同じ区切りで `docs/decisions.md` と利用者向け文書を更新する。
4. 秘密情報をコミットもチャット出力もしない。公開前に `gitleaks detect` を実行する。
5. 利用者への説明は日本語で簡潔に書く。

## 準備ツリーの確認

```bash
nix develop -c cmake --preset debug
nix develop -c cmake --build --preset debug
```

`IMFB_BUILD_TESTS=ON` と `IMFB_BUILD_SAMPLE=ON` は、対応するソースが入るまで CMake がエラーにする。
