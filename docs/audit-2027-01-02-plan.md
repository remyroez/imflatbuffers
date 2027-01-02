# ImFlatBuffers 監査レポート（2027-01-02）対応計画

作成日: 2027-01-02  
対象監査: [`docs/audit-2027-01-02.md`](./audit-2027-01-02.md)（対象コミット: `main` @ `5167406`）  
指揮・統合: Gemini  
精査参加: Claude（`claude-opus-5-6` / `high`: コア設計・API、`claude-sonnet-5-6` / `high`: サンプル・Web・配布物）、ChatGPT / Codex（`gpt-6.3-astra` / `high`: セキュリティ・テスト戦略、`gpt-6.3-astra` / `medium`: ビルド・依存・CI）、Gemini（ドキュメント・仕様整合・全体裁定）  
状態: **P1 実装・検証完了（WP-1〜WP-4、PR #1 へ反映済み・`main` マージ承認待ち）**

---

## 1. 基本方針（開発段階としてのトリアージ基準）

ImFlatBuffers はまだ開発段階（`0.1.0` 開発中）のソフトウェアであるため、監査レポートの全指摘を一律に詰め込まず、次の 3 区分で厳格に仕分ける。

1. **今すぐ対応（P1）**: 公開物としての信頼・法的義務・明確なバグ・低コストで予防効果が高い項目（文書矛盾の解消、未定義動作・dirty 誤判定の修正、最小限の回帰テスト、依存 SHA 固定・Web 権限最小化・Pages ライセンス同梱・Web 小不具合）。**P1 完了時点ではまだリリースタグを打たない**（タグ付けは API/配布境界が固まる Later 後）。
2. **次フェーズ・将来対応（Later）**: 有益だが開発段階の現時点では着手条件（API 互換性を約束する最初の配布前・`union` 設計合意・非信頼入力要件など）が揃ってから行う項目。
3. **現段階では見送り（Won't Do）**: 設計方針と反する項目、実測で問題がない項目、または現規模に対して過剰な項目。

---

## 2. 3 者精査の主要知見（監査レポートの検証と追加発見）

### 監査を超えて新たに捕捉した事項
- **一時 `Result<T>::Value()` の未定義動作（Claude Opus 実測）**: `T&& Value() &&`（`include/imflatbuffers.h:72`）が破棄される一時オブジェクトへの参照を返すため、`for (const auto& f : doc.Fields("").Value())` が C++20 で UB（ASan で `stack-use-after-scope`）になる。値返し `T Value() &&` への 1 行修正で解消可能。
- **無変更操作の dirty 範囲拡大（Claude Opus / Codex 実測）**: 監査が挙げた `Clear`・`SetPresent`・同一値 setter に加え、同一長の `VectorResize` と同一添字の `VectorSwap(v, i, i)` も dirty を立てる。
- **共有「文字列」の展開無制限（Claude Opus 実測）**: 100 万テーブル上限は文字列参照を数えないため、約 1 MiB の共有文字列入力で `Load()` が約 2.25 GB 消費して成功し、直後の `Rebuild()` が `OutOfRange` で失敗する（非信頼入力を前提とするなら P1、開発者・デモ前提なら Later 高）。
- **Web アップロード元ファイル名の喪失（Claude Sonnet 実測）**: `file_dialogs.cpp` が `file.name` を C++ へ渡さないため、ステータスに `/tmp/imfb_upload_1.bfbs` が表示され、保存時も直前名（`demo.bfbs` 等）に戻る。
- **Pages ライセンス同梱の必要範囲（Claude Sonnet / Claude Opus 確認）**: Wasm バイナリ配布では FlatBuffers・Dear ImGui・SDL 本体に加え、**SDL 同梱の `yuv2rgb`（BSD 3-Clause、`sdl3-src/src/video/yuv2rgb/LICENSE`、`index.wasm` 内にコンパイル済み）**、ImGui 埋め込みフォント（`imgui_draw.cpp:7901,8091` の ProggyClean / ProggyForever）、Emscripten SDK `LICENSE`、および `musl/COPYRIGHT` も必要。
- **`web` ジョブの `pages: write` 即時削除が可能（Codex 確認）**: 固定済み `actions/upload-pages-artifact@v5.0.1` は通常の artifact upload に委譲するため、`web` ジョブから `pages: write` を今すぐ削って `deploy` のみへ分離可能。
- **`Document::Load` のコピー前サイズ検証（Codex 確認）**: `src/document.cpp` が入力を `.assign()` でコピーしてから最大長判定しているため、コピー前へ移すと安全。

### 監査記述の訂正・実測による軌道修正
- **optional スカラー（`= null`）**: Claude Opus・Codex 双方の実測で `Presence()`・`SetPresent()`・`Clear()`・`ForceDefaults(true)` による往復が既に動作することを確認。P1 は専用テスト（`enum` 含む）とヘッダ注記 1 行のみで足りる。
- **毎フレーム再構築の負荷**: Claude Sonnet のネイティブ `-O2` 実測で 50,000 アイテム（1.6 MB）でも 1 回約 4.7 ms。性能最適化は不要。
- **コアと ImGui の分離難易度**: Claude Opus の実測で `document.cpp`・`codec.cpp`・`schema_model.cpp` には ImGui シンボル参照が 0 件。C++ 再設計は不要で、最初の外部配布前に CMake 変更だけで分離可能。
- **`FetchContent` の「毎回取得」**: 既存ビルド先では再利用される（Codex 指摘）。ただしタグ名からコミット SHA 固定へ変更する際は CMake 3.25 仕様上 `GIT_SHALLOW TRUE` の削除が必要（既存浅いツリーでは偶然通るため空ビルド先での確認が必須）。

---

## 3. 今すぐ対応する計画（P1：所有権非重複の 5 ワークパッケージ）

実装に着手する際は、ファイル所有権が一切衝突しない 5 パッケージへ分割し、複雑度・重要度に応じたモデルで実行する。

```text
WP-1 (Core, Claude Opus) ──▶ WP-2 (Tests, Codex High) ──┐
                                                        ├──▶ [統合・Web手動検証] ──▶ WP-4 (Docs, Gemini)
WP-3b (Web Sample, Claude Sonnet) ──▶ WP-3a (Build/CI, Codex Medium) ──┘
```

### WP-1: コア契約のバグ修正とコード衛生（オーナー回答待ち不要で着手可）
- **担当 / モデル**: Claude (`claude-opus-5-6` / `high`) — 高重要度・高複雑度
- **所有ファイル**: `include/imflatbuffers.h`, `src/document.cpp`, `src/schema_model.hpp`, `src/document_impl.hpp`（バージョン `0.1.0` は維持）
- **内容**:
  1. **無変更操作の dirty 抑止**: `edit()` の `apply` を必ず実行し変更有無（`bool`）を返す形とし、`dirty` は `state.dirty = state.dirty || static_cast<bool>(anchor) || changed;` として既存の dirty 状態を維持する。absent への `Clear`、present への `SetPresent`、present かつ格納バイト同一の各種 setter（`-0.0` と `+0.0` は別ビット扱い）、同長 `VectorResize`、`VectorSwap(v, i, i)` で clean→dirty にしない（absent→既定値・空文字・`VectorResize(0)` は present 化されるため dirty、`RequiredField` / `ReadOnly` エラー優先を維持）。
  2. **一時 `Result::Value()` の UB 修正**: `T&& Value() &&` を値返し `T Value() &&` に変更。
  3. **コピー前の入力サイズ上限チェック**: `Document::Load` / `CreateEmpty` で `.assign()` コピー前に最大長を検証（既存の `EmptyInput` / `InvalidSchema` / `InvalidBuffer` 順序・種別を維持）。
  4. **ヘッダ契約コメント明確化**:
     - `IsDirty()`: 無変更の成功は dirty にしない旨を追記。
     - `BaselineBytes()`: `CreateEmpty()` 直後はルート `(required)` 欠落時に `Load()` 不可であり、保存は `Rebuild()` / `RebuildAndCommit()` の戻り値を使う旨を明記（挙動自体は維持）。
     - optional スカラー: absent 時の getter は 0 相当を返し、`Presence()` で区別する旨を 1 行追記。
     - `DrawResult::Edited`: 「編集操作の適用成功」を表し、`IsDirty()` とは独立する旨を 1 行追記。
  5. **軽微な衛生修正**: `src/schema_model.hpp` の `imflatbuffers.h` 二重 include を削除、旧 snake_case 名の残存コメント（`src/document.cpp:394` の `dirty()`、`src/document_impl.hpp:21` の `draw()`）を更新。
- **検証基準**: `debug` / `sanitize` プリセットで `-Werror` ビルドと既存 26 テスト全通過。

### WP-2: コア回帰テストと最小ヘッドレス `Draw()` テスト（WP-1 の後）
- **担当 / モデル**: ChatGPT / Codex (`gpt-6.3-astra` / `high`) — 高重要度・中〜高複雑度
- **所有ファイル**: `tests/CMakeLists.txt`, `tests/document_tests.cpp`, `tests/schemas/optional.fbs`（新規）
- **内容**:
  1. **無変更操作 dirty 回帰テスト**: absent `Clear`、present `SetPresent`、同一値 setter（スカラー・文字列・struct・vector 要素・float 丸め後同値・符号付きゼロ）、同長 `VectorResize`、`VectorSwap(i, i)` が clean を維持し、既に dirty なら維持されること、absent→既定値・空文字・absent の `VectorResize(0)` は dirty になること、エラー種別（`RequiredField` / `ReadOnly`）が崩れないことを検証。
  2. **`CreateEmpty` + ルート `(required)` テスト**: `schemas/notes.fbs` をテスト登録し、初期 clean・基準 `Load` 失敗・`Rebuild` の `RequiredField`・設定後 commit & `Load` 成功・`Revert` 復元を確認。
  3. **optional スカラー往復テスト**: `tests/schemas/optional.fbs` に `int` / `bool` / `float` および **値 0 の列挙子を持たない `enum`** の `= null` を追加し、`DefaultText=="null"`・`GetEnumName` の `"0"` 境界・`Presence()`・明示 0/false の往復・`Clear` を検証。
  4. **一時 `Result::Value()` の range-for 寿命テスト**: `OK()` マクロを介さず `for (const auto& f : doc.Fields("").Value())` を直接記述し、戻り値の値型 `static_assert` と ASan 下での安全性を検証。
  5. **ヘッドレス ImGui による最小 `Draw()` テスト**: 既存 `imfb_tests` 内で (a) コンテキスト無し `ImFbErrorCode_NoImGuiContext`（元コンテキスト保存・復元）、(b) ヘッドレス ImGui コンテキスト（`IniFilename=nullptr`、フォントテクスチャ初期化）での 2 フレーム `Draw`（`legacy.fbs` → `current.fbs` の `deprecated` 含む）が `Edited==false`・`IsDirty()==false`・文書および再構築結果不変で通ることを検証（無入力時の不変性の保証として位置づけ、実 UI 操作試験とは区別する）。
     - ※ コピー前サイズ判定（WP-1 項目 3）のための非公開テスト開口部、および `State::unreported` 混在編集テスト用の非公開開口部（`src/editor_edits.hpp`）は過剰設計を避けるため P1 では作らない。
- **検証基準**: `nix develop -c` で `debug` / `sanitize` プリセットの全テスト通過（`-Werror`、ASan+UBSan）。

### WP-3b: Web サンプル小修正と `THIRD_PARTY_LICENSES.txt` 生成（WP-1 と並列可、WP-3a より先）
- **担当 / モデル**: Claude (`claude-sonnet-5-6` / `high`) — 中複雑度
- **所有ファイル**: `samples/sdl3/CMakeLists.txt`, `samples/sdl3/shell.html`, `samples/sdl3/file_dialogs.hpp`, `samples/sdl3/file_dialogs.cpp`, `samples/sdl3/app.hpp`, `samples/sdl3/app.cpp`
- **内容**:
  1. **Pages 向け `THIRD_PARTY_LICENSES.txt` 自動生成**: `samples/sdl3/CMakeLists.txt` の `if(EMSCRIPTEN)` で以下を見出し付き連結出力し、欠落時は configure を失敗させる。
     - 自作 `LICENSE`（MIT）
     - `flatbuffers-src/LICENSE`（Apache-2.0）
     - `imgui-src/LICENSE.txt`（MIT）および `imgui_draw.cpp:7901,8091` の ProggyClean / ProggyForever フォント著作権表記
     - `sdl3-src/LICENSE.txt`（zlib）および **`sdl3-src/src/video/yuv2rgb/LICENSE`（BSD 3-Clause）**
     - Emscripten SDK `LICENSE`（MIT/NCSA）および `system/lib/libc/musl/COPYRIGHT`（MIT）
  2. **`shell.html` へのライセンスリンク追加**: 右下に控えめな固定リンク `<a href="THIRD_PARTY_LICENSES.txt" target="_blank" rel="noopener">Licenses</a>`（適切な `z-index`、スクロールバー非重複確認）。
  3. **アップロード元ファイル名の保持**: JS から `file.name` を C++ へ渡し、表示名・保存ファイル名に反映（ステータス文言も `Download started:` へ修正）。
  4. **Web ファイル選択の固着解消**: Emscripten 版 `show()` の先頭（Open / Save 双方）で `web_requests` と古い `<input>` を破棄して新規要求で差し替え、無視された遅延完了の MEMFS 一時ファイルも削除する。ツールバー無効化は `requested_dialog_` のみとする（ネイティブ側は無変更）。
  5. **Web 誤選択ファイルサイズ上限ガード**: `arrayBuffer()` 前に `File.size` を確認し、デモ用上限 **16 MiB** 超過時は理由を返して拒否する（※「大きなファイルの誤選択防止」であり、共有文字列展開によるメモリ増大全般の防御ではない旨を明記）。
  6. **旧コメント更新**: `samples/sdl3/app.cpp:275` の `load()` → `Load()`。
- **検証基準**: `nix develop -c` でネイティブ `debug` / `sanitize` ビルド、および `nix develop .#web -c` で Web ビルドと `THIRD_PARTY_LICENSES.txt` 生成・全節含有を確認。

### WP-3a: 依存 SHA 固定・CI 権限縮小・Linux `release` 追加（WP-3b の後、オーナー承認要）
- **担当 / モデル**: ChatGPT / Codex (`gpt-6.3-astra` / `medium`) — 中複雑度
- **所有ファイル**: `cmake/imfb_dependencies.cmake`, `.github/workflows/ci.yml`, `flake.nix`（コメントのみ）, `SECURITY.md`（新規）
- **前提条件**: 決定 6 の SHA 固定変更および CI 確認用 PR/ブランチの push はオーナー確認済み。`SECURITY.md` 公開前にリポジトリ設定で GitHub Private Vulnerability Reporting を有効化すること。
- **内容**:
  1. **`FetchContent` のコミット SHA 固定**: `docs/decisions.md` の確認済み 3 SHA（FlatBuffers `7e163021e59cca4f8e1e35a7c828b5c6b7915953`, Dear ImGui `1ddd7ee13d12cf2663ca175141e38398fab39711`, SDL `4efb4a0d95e8187a77f2574d197e6843e483c5bf`）を `GIT_TAG` に設定し、3 件とも `GIT_SHALLOW TRUE` を削除（版番号はコメントおよび `flatc` 照合変数に残す）。空ビルド先から native / web を構成して HEAD 一致と所要時間を確認（SDL クローンが CI 上で過度に重い場合のみコミット指定 URL + `URL_HASH SHA256` へ切替）。
  2. **CI 権限の最小化**: `.github/workflows/ci.yml` の `web` ジョブから `pages: write` を削除し、書き込み権限（`pages: write`・`id-token: write`）を `deploy` のみへ完全分離。
  3. **ライセンス成果物の検証・ステージング**: `Verify Web artifacts`（PR でも実行されるステップ）に `THIRD_PARTY_LICENSES.txt` の非空・主要節確認と `index.html` 内リンク確認を追加し、`Stage Pages site` でも `_site/` へコピー・検査する。
  4. **Linux `release` プリセット追加**: `native` マトリクスに `release` を追加（`debug`, `sanitize`, `release`）し、最適化ビルドでの警告・テスト・サンプルリンクを検証。
  5. **`flake.nix` コメント追記**: `hardeningDisable = [ "fortify" ]` に「適用範囲（default シェル全体）と理由未確認、将来 Linux 実測で要否再評価」のコメントを 1 行添える（挙動変更や撤去実測は Later）。
  6. **`SECURITY.md` 追加**: GitHub Private Vulnerability Reporting を窓口とし、対象（開発版・依存版・機密データ非公開）を絞った簡潔な 1 枚を追加（応答期限は約束しない）。
- **検証基準**: 空ビルド先からの `debug` / `sanitize` / `release` / `web` 構成・ビルド・テスト成功、および承認後の PR / `main` CI 全ジョブ緑＋アノテーション 0 件。

### Web 手動検証（WP-1 + WP-3b 統合後、コード変更なし）
- **担当**: オーナー（または指定担当者）
- **P1 必須条件**: デスクトップ主要 1 ブラウザ（例: Chrome）で Open schema / Open data / キャンセル復帰（2 回連続含む）/ Save data（`flatc --json` 照合）/ 無編集再保存 `cmp` / Save schema `cmp` / サイズ接頭辞 / `notes.bfbs` 必須ガード / `Licenses` リンク表示を確認し、ブラウザ版と日付を記録。残りのブラウザ（Firefox / Safari）は未検証のまま明記し後から追記可能とする。

### WP-4: 全ドキュメント・バージョン・仕様の正の一本化（WP-1〜3a および Web 手動検証の完了後）
- **担当 / モデル**: Gemini（文書・仕様整合担当）
- **所有ファイル**: `docs/decisions.md`, `docs/m1-m3-plan.md`, `docs/architecture.md`, `docs/roadmap.md`, `AGENTS.md`, `CLAUDE.md`, `CHANGELOG.md`, `README.md`, `README.ja.md`, `samples/sdl3/README.md`, `samples/sdl3/README.ja.md`
- **内容**:
  1. **正の階層の統一**: 公開 API は `include/imflatbuffers.h`、現行決定は `docs/decisions.md`、設計は `docs/architecture.md` と統一。`AGENTS.md` / `docs/decisions.md` の運用体制（リーダー・指揮の扱い）も実態に整合させる。
  2. **`docs/m1-m3-plan.md` のアーカイブ明示**: 本文は書き換えず先頭バナーで「2027-01-01 時点の M1〜M3 歴史的契約であり現行仕様は `include/imflatbuffers.h` / `docs/decisions.md` が正」と宣言。
  3. **古い状態表示・リンク切れ・旧 API 名の全除去**: 全ファイルの「未実装」「準備ツリー」「プリセット OFF」「公開ヘッダ 5 枚」「`snake_case`」「M4 未実装」を現行事実へ更新し、存在しない `include/imflatbuffers/*.hpp` と `.github/workflows/pages.yml` へのリンクを除去。
  4. **README（日英）の期待値調整と導線改善**:
     - 概要直下に「現時点では `union`・固定長 `array`・64 ビットオフセットを含むスキーマは非対応（`ImFbErrorCode_UnsupportedType`）」を明記。
     - ホストアプリへの最小組み込み例（20 行程度）と、現時点の前提（`add_subdirectory`、`flatc` 必須、`imfb_imgui` 1.93.1 同梱、`install()` 未提供、共有テーブルはデコード時に木へ展開、Web デモは信頼済み入力前提）を明記。
     - Linux / Web / CI / GitHub Pages および Web 手動確認の結果を最新化。
  5. **`CHANGELOG.md` の整理**: コード上の `0.1.0` を維持しつつ、`CHANGELOG.md` の雛形と実装の記述矛盾を解消する（P1 完了時点ではタグ未付与）。

---

## 4. 次フェーズ・将来対応に回す項目（Later）

| 項目 | 優先目安 | 着手トリガー・概要 |
| :--- | :--- | :--- |
| 共有文字列・vector 展開量のデコード前上限 | Later 高（非信頼入力前提なら P1 繰り上げ） | `TableWalker` で展開後サイズを積算し `LimitCheck` と基準共有（約 1 MiB→2.25 GB 展開＋`Rebuild` 失敗の解消）。 |
| `DrawResult` の編集エラー統合（`State::unreported` 廃止） | Later 高（API 互換性を約束する最初のリリース前） | `DrawResult` に `EditError` を載せ、隠れた繰り越し状態と `Revert()` 後の残存を除去（軽微な破壊的変更）。 |
| コア／ImGui の CMake ターゲット分割＋ホスト ImGui 注入＋配布 | Later 中（最初の外部配布・タグ前） | `imflatbuffers`（コアのみ）と `imflatbuffers_imgui` へ分割、`IMFB_IMGUI_TARGET` を用意し、その後 `install()` / CMake Config を一組で整備。 |
| スキーマ到達可能性チェック → 固定長 `array` → `union` → `[union]` | Later 中 | ルート到達型のみ未対応検査対象にした後、`array` → `union`（別途設計合意必須）の順で対応。 |
| FlatBuffers `v26.12.11` 追従 | Later 中 | 上流 verifier 修正の反射経路影響と Nixpkgs `flatc` 版を確認し、`flake.nix` と `FetchContent` を一括更新。 |
| `flake.nix` の `hardeningDisable = [ "fortify" ]` 実測・見直し | Later 低 | Linux で外した場合の `debug`/`sanitize`/`release` を比較し、不要なら撤去、必要なら Debug 限定へ絞る。 |
| サンプルの「読込時点へ戻す」→ 簡易 Undo | Later 低〜中 | サンプルを技術デモから実用エディタへ引き上げる段階で `App` 側に追加（ライブラリ API には入れない）。 |
| テストランナーの単一ケース指定（`imfb_tests <dir> [case]`） | Later 低 | テスト実行時間やケース数が増えて個別実行が必要になった時点。 |
| libFuzzer 等の継続ファジング基盤 | Later 低 | FlatBuffers 更新および入力範囲拡大後、保守体制と実行コストを見極めて導入。 |
| `macos-latest` / Windows CI・Flake コンパイラ固定・`clang-format`/`clang-tidy`/`.editorconfig`・macOS git 回避整理 | Later 低 | マルチ OS 配布・コントリビュータ増加の段階で順次整備。 |

---

## 5. 現段階では対応しない・見送る項目（Won't Do）

- **move 後 `Document` の全メソッド null 検査 / `Result::Value()` の `abort()` 廃止**: 明示契約として維持（必要ならデバッグ `assert` のみ）。
- **共有テーブルの DAG 同一性保持**: 独立編集できる木展開を意図的仕様として文書に明記。
- **64 ビットオフセット / `Vector64`**: 全展開・都度再構築モデルと不整合のため拒否維持。
- **自動再構築の廃止・手動トグル・再構築性能最適化**: 決定 9 維持。1.6 MB で 4.7 ms 実測済みで不要。
- **デモ題材の拡張・検索・差分・生バイト・履歴 UI**: 開発段階のスコープ外。
- **その他**: `PUBLIC`→`PRIVATE` 単独変更、`pkg-config` 二重管理、外部テストフレームワーク移行、CTest ケース別登録、CSP 目的のホスティング変更、`Error::Detail` 多言語化、日英併記の廃止、残り 2 ブラウザの P1 必須化。

---

## 6. オーナー確認済みの決定（2027-01-02）

1. **バージョンと `CHANGELOG.md`（WP-1 / WP-4）**: コードは `0.1.0` のまま維持し、`CHANGELOG.md` の雛形と実装の記述矛盾を整理する。Git タグ付けは API 整理・ImGui 分離後の Later に回す。
2. **`FetchContent` の SHA 固定（決定 6 の変更）と CI 先行確認（決定 8）（WP-3a）**: タグ名から確認済みコミット SHA 固定（`GIT_SHALLOW` 削除）へ変更し、実装時は PR / ブランチで Linux `release` を含む CI を事前確認する（WP-4 で `docs/decisions.md` の決定 6 も更新）。
3. **現段階の入力信頼範囲・Web 上限・`SECURITY.md`（WP-3a / WP-3b / Later 境界）**: 開発者・デモ用の信頼済み入力前提とし、共有文字列の展開上限は Later、Web の誤選択ガード上限は **16 MiB** とする。`SECURITY.md` は GitHub Private Vulnerability Reporting を有効化して掲載する。
4. **Web 手動検証の P1 完了条件（WP-3b → WP-4）**: WP-1 + WP-3b 統合後にオーナーがデスクトップ 1 ブラウザ（Chrome 等）で主要 8 項目を確認して README へ反映し、残りブラウザは未検証表記で Later に回す。

---

## 7. 3 者最終確認（計画レビュー記録）

| レビュアー | モデル / effort | 判定 | 主な確認結果・本計画書への反映 |
| :--- | :--- | :--- | :--- |
| **ChatGPT / Codex** | `gpt-6.3-astra` / `high` | 条件付き承認 → **反映済み** | 依存 3 件の SHA 一致・`GIT_SHALLOW` 削除・`web` 権限削除・`T Value() &&`・無入力 `Draw` P1（混在開口部 Later）を確認。既存 `dirty` 維持・absent `VectorResize(0)`・直接 range-for＋`static_assert`・PR 段階でのライセンス検証・オーナー確認 4 問の絞り込みを反映。 |
| **Claude** | `claude-opus-5-6` / `high` | 条件付き承認 → **反映済み** | トリアージ骨格・WP-1 設計・`State::unreported` 開口部見送りに賛成。サイズ境界テスト削除、P1 非タグ付けによる矛盾解消、WP-3 の 3a/3b 分割と `ci.yml` 所有者・順序確定、SDL `yuv2rgb`（BSD 3-Clause）追加、決定 6/8 と `0.2.0` 担当の明記、fortify 実測 Later 化、`optional.fbs` enum 追加、1 ブラウザ必須化をすべて反映。 |
| **Gemini（指揮官）** | 当セッション | **承認** | 3 者の指摘をすべて統合し、全 5 パッケージのファイル所有権非重複・順序整合・開発段階としての適正粒度（過剰設計の排除）・既存決定との整合を確認。 |
