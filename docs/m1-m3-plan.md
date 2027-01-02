# ImFlatBuffers — M1〜M3 実装契約（歴史的アーカイブ / Historical Archive）

[日本語](#日本語) | [English](#english)

> **歴史的記録 / Historical Archive (Superseded 2027-01-02):**  
> この文書は 2027-01-01 時点の M1〜M3 初期設計ロックを経緯保存のためそのまま残したアーカイブです。現行の公開 API（単一ヘッダ `include/imflatbuffers.h`・`namespace ImFlatBuffers`・PascalCase・無変更編集の dirty 抑止・`T Value() &&`）、M4（Emscripten / 統合 CI / Pages）、および `FetchContent` のコミット SHA 固定によって置き換えられています。**現行仕様の正は [`include/imflatbuffers.h`](../include/imflatbuffers.h)、[`docs/decisions.md`](./decisions.md)、および [`docs/architecture.md`](./architecture.md) を参照してください。**
>
> This document is preserved as a historical archive of the 2027-01-01 M1–M3 design lock. It has been superseded by the implemented single-header `ImFlatBuffers` API (`include/imflatbuffers.h`), PascalCase naming, no-op dirty suppression, `T Value() &&`, M4 Web/CI/Pages, and commit-SHA `FetchContent` pinning. **Refer to [`include/imflatbuffers.h`](../include/imflatbuffers.h), [`docs/decisions.md`](./decisions.md), and [`docs/architecture.md`](./architecture.md) as the current source of truth.**

> **状態 / Status (2027-01-01 当時の注記):** 設計のみを固定した。2027-01-01 時点でコア、テスト、SDL3 サンプルは未実装。このファイルは [`docs/decisions.md`](./decisions.md) の下位契約である。矛盾したら `docs/decisions.md` を正とする。リーダー以外はこのファイルを編集しない。
>
> Design lock only. The core, tests, and SDL3 sample are not implemented. This file is subordinate to [`docs/decisions.md`](./decisions.md). Only the leader edits it.

コードブロックの宣言が公開 API の正である。説明文は日英で同じ規則を述べる。

The code blocks are the public API. The Japanese and English prose state the same rules.

---

## 日本語

### 1. 依存の取得

`cmake/imfb_dependencies.cmake` に閉じる。ルートの `CMakeLists.txt` が include する。M4 は同じファイルと同じタグを、Emscripten ツールチェーンから使う。Nix の `sdl3` / `flatbuffers` パッケージはリンクしない。`flatc` 実行ファイルだけ Nix のものを使う。

| 名前 | `GIT_REPOSITORY` | `GIT_TAG` | 取得条件 |
| :--- | :--- | :--- | :--- |
| FlatBuffers | `https://github.com/google/flatbuffers.git` | `v25.12.19` | 常に |
| Dear ImGui | `https://github.com/ocornut/imgui.git` | `v1.93.1` | 常に |
| SDL | `https://github.com/libsdl-org/SDL.git` | `release-3.4.22` | `IMFB_BUILD_SAMPLE=ON` のときだけ |

`GIT_SHALLOW TRUE` でよい。タグを SHA に置き換えない。configure の前に、次をキャッシュへセットしてから `FetchContent_MakeAvailable` する。

FlatBuffers:

* `FLATBUFFERS_BUILD_FLATLIB=ON`
* `FLATBUFFERS_BUILD_TESTS=OFF`
* `FLATBUFFERS_BUILD_FLATC=OFF`
* `FLATBUFFERS_BUILD_FLATHASH=OFF`
* `FLATBUFFERS_BUILD_SHAREDLIB=OFF`
* `FLATBUFFERS_BUILD_BENCHMARKS=OFF`
* `FLATBUFFERS_BUILD_GRPCTEST=OFF`
* `FLATBUFFERS_INSTALL=OFF`
* `FLATBUFFERS_STRICT_MODE=OFF`
* `FLATBUFFERS_CODE_COVERAGE=OFF`
* `FLATBUFFERS_LIBCXX_WITH_CLANG=OFF`

この OFF は必須である。`v25.12.19` の既定は ON で、Clang に libc++ を強制する。

SDL（サンプルのときだけ、`FORCE` してよい）:

* `SDL_SHARED=OFF`
* `SDL_STATIC=ON`
* `SDL_DIALOG=ON`
* `SDL_TEST_LIBRARY=OFF`
* `SDL_TESTS=OFF`
* `SDL_EXAMPLES=OFF`
* `SDL_INSTALL=OFF`

リンクは `SDL3::SDL3`。`v25.12.19` の FlatBuffers ターゲット名は静的ライブラリ `flatbuffers`。

ImGui に上流の CMake プロジェクトは使わない。FetchContent のソースディレクトリから次だけを静的ライブラリ `imfb_imgui` にする。

* `imgui.cpp`
* `imgui_draw.cpp`
* `imgui_tables.cpp`
* `imgui_widgets.cpp`
* `misc/cpp/imgui_stdlib.cpp`

インクルードは ImGui ルートと `misc/cpp`。`IMGUI_ENABLE_DOCKING` は定義しない。`backends/imgui_impl_sdl3.cpp` と `backends/imgui_impl_sdlrenderer3.cpp` は `samples/sdl3` だけがコンパイルする。

`find_program` で `flatc` を必須にし、`--version` の出力に `25.12.19` が無ければ `FATAL_ERROR` にする。

ライセンスファイルは FetchContent の展開先に置いたままにする。自作ターゲットのソース一覧に依存の `.cpp` を、上記 ImGui のコンパイル以外で混ぜない。依存の LICENSE を削除しない。

### 2. 自作ターゲットと警告

* `imflatbuffers` は STATIC。公開インクルードは `${CMAKE_CURRENT_SOURCE_DIR}/include`。`PUBLIC` で `flatbuffers` と `imfb_imgui` をリンクする。C++20、拡張なし。
* `imfb_tests` は `IMFB_BUILD_TESTS=ON` のときだけ。CTest の名前は `imfb_tests`。
* `imfb_sample` は `IMFB_BUILD_SAMPLE=ON` のときだけ。
* `IMFB_WARNINGS_AS_ERRORS` と `-Wall -Wextra -Wpedantic` は自作ターゲットだけ。依存には付けない。
* `IMFB_ENABLE_SANITIZERS` は `-fsanitize=address,undefined` を `imflatbuffers`、`imfb_tests`、`imfb_sample`、FetchContent の `flatbuffers` に付ける。実行時に無視されないよう、コンパイルとリンクの両方に付ける。
* サブディレクトリの `CMakeLists.txt` が無いのに該当オプションが ON なら `FATAL_ERROR`。準備ツリーの「予約」という文言は、コアが実装する時点で置き換える。
* `CMakePresets.json` の `IMFB_BUILD_TESTS` と `IMFB_BUILD_SAMPLE` は OFF のまま。リーダーが三つの実装を一つのツリーへ載せたあとに ON にする。
* install ルールは M1〜M3 では足さない。

### 3. 公開ヘッダ

置いてよい公開ヘッダは次の五つだけである。`version.hpp` の既存シンボル（`version_major` / `version_minor` / `version_patch` / `version_string()` が `"0.1.0"`）は変えない。

* `include/imflatbuffers/version.hpp`
* `include/imflatbuffers/error.hpp`
* `include/imflatbuffers/document.hpp`
* `include/imflatbuffers/editor.hpp`
* `include/imflatbuffers/imflatbuffers.hpp`

`document.hpp` は `<flatbuffers/...>`、`<SDL3/...>`、`imgui.h` を include しない。`editor.hpp` は `imgui.h` を include してよい。SDL はどの公開ヘッダにも出さない。PIMPL で `Document` の実装を隠す。

`error.hpp`:

```cpp
namespace imflatbuffers {

enum class ErrorCode {
  Ok = 0,
  EmptyInput,
  InvalidSchema,
  InvalidBuffer,
  IdentifierMismatch,
  UnsupportedType,
  UnknownPath,
  TypeMismatch,
  OutOfRange,
  RequiredField,
  ReadOnly,
  DepthExceeded,
  NoImGuiContext,
  Internal,
};

struct Error {
  ErrorCode code = ErrorCode::Ok;
  std::string detail;
};

template <typename T>
class Result {
 public:
  static Result success(T value);
  static Result failure(Error error);
  explicit operator bool() const noexcept;
  T& value() &;
  const T& value() const&;
  T&& value() &&;
  const Error& error() const;
};

template <>
class Result<void> {
 public:
  static Result success();
  static Result failure(Error error);
  explicit operator bool() const noexcept;
  const Error& error() const;
};

}  // namespace imflatbuffers
```

`operator bool` が真のときだけ `value()` を呼ぶ。偽のときに `value()` を呼ぶのは契約違反であり、例外ではなく診断で止めてよい。公開関数は例外を外へ出さない。失敗した操作は `Document` を変化させない。

`document.hpp` の型とメンバは次のとおり。移動可、コピー不可。

```cpp
namespace imflatbuffers {

struct LoadOptions {
  bool size_prefixed = false;
  bool check_identifier = true;
};

struct Buffer {
  std::vector<std::uint8_t> bytes;
  bool size_prefixed = false;
};

enum class Presence { Absent, Present };

enum class FieldKind {
  Bool, Int, UInt, Float, Enum, String, Struct, Table, Vector, Unsupported
};

struct FieldView {
  std::string name;
  FieldKind kind = FieldKind::Unsupported;
  Presence presence = Presence::Absent;
  bool deprecated = false;
  bool required = false;
  std::string default_text;
  std::string value_text;
};

struct DrawResult {
  bool edited = false;
};

class Document {
 public:
  Document(Document&&) noexcept;
  Document& operator=(Document&&) noexcept;
  ~Document();
  Document(const Document&) = delete;
  Document& operator=(const Document&) = delete;

  static Result<Document> load(std::span<const std::uint8_t> schema_bfbs,
                               std::span<const std::uint8_t> data,
                               LoadOptions options);
  static Result<Document> create_empty(std::span<const std::uint8_t> schema_bfbs,
                                       LoadOptions options);

  const LoadOptions& options() const;
  bool dirty() const noexcept;
  void revert();

  Result<Buffer> rebuild() const;
  Result<Buffer> rebuild_and_commit();

  std::span<const std::uint8_t> schema_bytes() const;
  std::span<const std::uint8_t> baseline_bytes() const;

  Result<Presence> presence(std::string_view path) const;
  Result<void> clear(std::string_view path);
  Result<void> set_present(std::string_view path);

  Result<bool> get_bool(std::string_view path) const;
  Result<void> set_bool(std::string_view path, bool value);
  Result<std::int64_t> get_int(std::string_view path) const;
  Result<void> set_int(std::string_view path, std::int64_t value);
  Result<std::uint64_t> get_uint(std::string_view path) const;
  Result<void> set_uint(std::string_view path, std::uint64_t value);
  Result<double> get_real(std::string_view path) const;
  Result<void> set_real(std::string_view path, double value);
  Result<std::string> get_string(std::string_view path) const;
  Result<void> set_string(std::string_view path, std::string_view value);
  Result<std::string> get_enum_name(std::string_view path) const;
  Result<std::int64_t> get_enum_value(std::string_view path) const;
  Result<void> set_enum(std::string_view path, std::string_view enumerator_name);
  Result<std::vector<std::string>> enum_names(std::string_view path) const;

  Result<std::size_t> vector_size(std::string_view path) const;
  Result<void> vector_resize(std::string_view path, std::size_t size);
  Result<void> vector_erase(std::string_view path, std::size_t index);
  Result<void> vector_swap(std::string_view path, std::size_t a, std::size_t b);

  Result<std::vector<FieldView>> fields(std::string_view object_path) const;
};

}  // namespace imflatbuffers
```

`editor.hpp`:

```cpp
namespace imflatbuffers {
Result<DrawResult> draw(Document& document);
}
```

`imflatbuffers.hpp` はこの五つを include する（`version.hpp` を含む）。

`src/` の `.cpp` の分割はコア担当の自由とする。ただし `src/` は SDL を include しない。再構築は `flatbuffers::FlatBufferBuilder` の新しいインスタンスだけで行う。`GetMutableRoot` や文字列・vector の `mutate` で既存バッファを伸ばさない。

### 4. 振る舞い

#### ロード

* `schema_bfbs` または `data` が空なら `EmptyInput`。`create_empty` はスキーマが空なら `EmptyInput`。
* スキーマは `reflection::VerifySchemaBuffer` と `reflection::GetSchema`（`v25.12.19` の `reflection_generated.h`）で検証する。失敗は `InvalidSchema`。
* データは `LoadOptions::size_prefixed` に合わせて `flatbuffers::Verify` か `flatbuffers::VerifySizePrefixed` で、スキーマのルート `reflection::Object` に対して検証する。失敗は `InvalidBuffer`。フラグの自動検出はしない。
* スキーマの `file_ident()` が 4 バイトで、`check_identifier` が真なら、バッファの識別子が一致しなければ `IdentifierMismatch`。識別子が無いスキーマではこの検査をスキップする。
* フィールドの基底型または要素型が union、union vector、または固定長 array なら `UnsupportedType`。一部のフィールドだけ開かない。FlexBuffers バッファはデータとして受け付けない。
* テーブルの入れ子が 64 を超えたら `DepthExceeded`。verifier が拒否した壊れたオフセットは `InvalidBuffer`。どちらの場合もプロセスを落とさない。
* 成功した load は dirty が偽。基準バッファは入力バイトのコピー。
* `create_empty` はルート table だけを present にし、直下のフィールドはすべて absent にする。dirty は偽。`options.size_prefixed` は以後の rebuild に引き継ぐ。

#### パス

区切りは `.`。ベクタ添字は10進の `[n]`。例: `items[0].position.x`、`items[0].tags[1]`、`items[0].children[0].id`。ルートのフィールド一覧は `fields("")`。未知の名前、範囲外の添字、文法違反は `UnknownPath`。

struct のメンバ（`position.x`）に `clear` はできない。`TypeMismatch`。struct フィールド自体（`position`）は table のフィールドなので `clear` と `set_present` ができる。

#### absent とデフォルト

* スカラー、enum、string の getter は、absent でも成功し、スキーマのデフォルトを返す。string のデフォルトは空文字。enum のデフォルトはスキーマの既定値。
* `vector_size` は absent のとき成功して 0 を返す。present な空 vector も 0 である。区別は `presence` だけが行う。
* `set_*` と `vector_resize` は、対象が absent なら present にしてから書く。`vector_erase` と `vector_swap` は、absent または範囲外なら `TypeMismatch` か `UnknownPath` で、状態は変えない。
* 値がデフォルトと等しい `set_int` / `set_real` / `set_bool` / `set_enum` も present のまま残す。rebuild は `ForceDefaults(true)` とし、present なフィールドだけを `AddElement` する。absent は加算しない。
* present な空 string は空の string オフセット。absent な string はオフセット 0。present な長さ 0 の vector と absent な vector も同様に区別する。empty table と absent table も区別する。
* `set_present` は、スカラーと enum をデフォルト値で present、string を空で present、vector を長さ 0 で present、struct をゼロ相当で present、table を「自身は present、子は absent」にする。
* `clear` は absent にする。`required` なフィールドへの `clear` は `RequiredField` で、状態は変えない。
* 整数幅に入らない `set_int` / `set_uint` は `OutOfRange`。符号の違う setter は `TypeMismatch`。float フィールドに `set_int` も `TypeMismatch`。
* `deprecated` への `set_*`、`clear`、`set_present`、vector 変更は `ReadOnly`。getter と `presence` は使える。
* rebuild は、present な deprecated の値をそのまま書く。absent な deprecated は書かない。

#### dirty と再構築

* setter が成功したら dirty は真。`revert()` は最後の load / create_empty / 成功した `rebuild_and_commit` の基準へ戻し、dirty を偽にする。
* `rebuild()` は新しいバッファを返すだけである。dirty も基準も変えない。識別子はスキーマの `file_ident` が 4 バイトのときだけ `Finish` / `FinishSizePrefixed` に渡す。サイズ接頭辞は `options.size_prefixed` に従う。
* `rebuild_and_commit()` は成功時だけ基準を新しいバイトへ置き換え、dirty を偽にする。失敗時はどちらも変えない。
* サンプルは、ImGui の描画のあと、フレーム末尾に `if (document.dirty())` で `rebuild_and_commit()` を呼ぶ。失敗したらバイト列は置き換えず、エラー文字列を次のフレームに表示し、dirty は真のまま。手動 Rebuild ボタンは同じ関数をその場で呼ぶ。

#### 描画

`draw` は現在の ImGui コンテキストが無ければ `NoImGuiContext`。`NewFrame`、`Render`、ホストウィンドウの `Begin` / `End` は呼ばない。呼び出し側がすでにウィンドウを開いている前提で、フィールドツリーだけを描く。

* ID はフィールドパスごとの `PushID` / `PopID`。
* bool は `Checkbox`。整数は幅に合った `ImGuiDataType_S8` から `S64` / `U8` から `U64` の `InputScalar`。float は `ImGuiDataType_Float`、double は `ImGuiDataType_Double`。
* enum は `BeginCombo`。string は `misc/cpp/imgui_stdlib.h` の `InputText(const char*, std::string*, ...)`。
* struct と table は `TreeNodeEx`。vector は要素ごとの行と、追加・削除・隣接交換。
* absent は `(absent)` と `default_text` を見せ、Set を出す。present は Clear を出す。ただし `required` の Clear は出さない。
* `table`、`string`、`vector` には Set と Clear を必ず出す（required の Clear を除く）。
* deprecated は `BeginDisabled` / `EndDisabled` で包み、Set も Clear も出さない。
* ウィジェットが値を変えたら、対応する setter を呼ぶ。`DrawResult.edited` は、その呼び出しで setter が一つでも成功したら真。
* ドッキングとマルチビューポートの ConfigFlag は立てない。

### 5. サンプルが起動時に作るバッファ

ライブラリにデモ専用の構築関数は置かない。サンプルが公開 API で作る。使用する `.bfbs` は、ビルドが `flatc --binary --schema -o <build> schemas/demo.fbs` で生成したものを、サンプルの実行ファイルから読める位置（コンパイルで埋めるか、実行時にビルド成果物のパスを渡す）に置く。`.bfbs` はコミットしない。

起動直後、ダイアログを待たずに次を作り、`rebuild_and_commit()` して dirty を偽にする。

* `title` = `"Demo"`
* `revision` = `1`（スキーマ既定の 0 とは違う present）
* `items` の長さ 1
* `items[0].id` = `1`、`name` = `"Item"`、`kind` = `Tool`、`enabled` = `true`、`quantity` = `1`
* `items[0].score` は absent のまま（既定の float と表示で区別できること）
* `items[0].position` は present で `x = 0`、`y = 0`
* `items[0].tags` の長さ 1、`tags[0]` = `"demo"`
* `items[0].children` は absent のまま

識別子はスキーマどおり `IMFB`。初期バッファはサイズ接頭辞なし（`LoadOptions` の既定）。

ダイアログは `allow_many = false`。フィルタの pattern は拡張子をセミコロン区切りで渡す（SDL の `SDL_DialogFileFilter`）。スキーマは `bfbs`、データは `bin` と、すべてのファイルを選ばせる `*` の両方を出す。コールバックが別スレッドでも、`Document` とファイル IO はメインスレッドだけが行う。開いた `.bfbs` は `create_empty` か、既存データとの `load`。データファイルは現在のスキーマで `load`。保存は、dirty なら先に `rebuild_and_commit()` し、スキーマは `schema_bytes()`、データは `baseline_bytes()` を書く。

`SDL_MAIN_USE_CALLBACKS` を `<SDL3/SDL_main.h>` より前に定義する。`main` は書かない。

### 6. テスト

ランナーは自前である。gtest、Catch2、doctest、その他のテストフレームワークを FetchContent しない。「依存ゼロ」はこの意味であり、`imflatbuffers` と FlatBuffers ヘッダへのリンクは許す。ImGui をテストから呼ばなくてよい。

`tests/CMakeLists.txt` が `tests/schemas/*.fbs` を `flatc --binary --schema` でビルドディレクトリへ出す。`schemas/demo.fbs` はテストも読むが、内容は変えない。網羅用スキーマは `tests/schemas/` に置き、少なくとも次を含む。

* bool、byte、ubyte、short、ushort、int、uint、long、ulong、float、double
* enum、string、struct、table の入れ子、string の vector、table の vector
* 既定値、`(required)` のフィールド、`(deprecated)` のフィールド
* `file_identifier`（demo の `IMFB` とは別でよい）

union を含む小さなスキーマも `tests/schemas/` に置き、`load` が `UnsupportedType` になることを確認する。

最低限のケース名（テストバイナリが失敗時にこの名前を stdout へ出す）:

1. `demo_roundtrip` — 第5節と同じ内容を API で作り、rebuild して load し、値・`IMFB`・サイズ接頭辞なしが一致する。
2. `demo_nested` — `children` に Item を入れ、往復する。
3. `absent_versus_present_default` — absent の int は既定を読み present は偽。既定値を `set_int` したあとの rebuild では present。`clear` で absent に戻る。
4. `empty_string_and_vector` — present な空 string / 空 vector と absent が往復後も区別される。
5. `scalar_widths` — 上の全幅を往復する。幅を超える set は `OutOfRange` で状態が変わらない。
6. `enum_by_name` — 名前で set する。未知の列挙名は `TypeMismatch` で、状態は変えない。
7. `struct_presence` — struct フィールドの clear と、メンバへの clear が `TypeMismatch`。
8. `deprecated_readonly` — setter は `ReadOnly`。present な値は rebuild 後も present で同じ値。
9. `required_clear` — `clear` が `RequiredField`。
10. `size_prefix` — `size_prefixed=true` で往復する。フラグを逆にすると `InvalidBuffer`。
11. `identifier_mismatch` — 違う識別子を `check_identifier=true` で拒否する。
12. `truncated_buffer` — 途中で切れたバッファを拒否する。
13. `bad_offset` — 範囲外オフセットを拒否し、サニタイザで落ちない。
14. `union_schema_rejected` — `UnsupportedType`。
15. `set_and_clear_table_string_vector` — table、string、vector の `set_present` と `clear`。

失敗の終了コードは 0 以外。成功は 0。

### 7. 担当、依存、完了条件

ファイル所有権の表は [`docs/decisions.md`](./decisions.md) にある。ここには作業順だけを書く。

| フェーズ | 誰 | 並列 | 完了 |
| :--- | :--- | :--- | :--- |
| A | コア（Opus `high`） | テスト・サンプルとファイルは重ならないので同時に書き始めてよい | 下のコアコマンドが通る。公開ヘッダが第3節と一致する |
| B | テスト（Codex `high`）とサンプル（Sonnet `high`） | 互いに並列。リンク確認はフェーズ A の CMake とライブラリが同じツリーにあることが要る | 下の各コマンドが通る |
| C | 監査（Codex `high`、編集なし）と文書（Antigravity） | 互いに並列。A と B が一つのブランチで検証できたあと | 監査は指摘だけを返す。文書は実装された事実だけを日英で書く |

API が足りないとき、テストとサンプルは `include/` と `src/` を編集しない。リーダーへ不足を返す。

ワーカーは自分のブランチへコミットしてよい。`main` へのマージと `origin` への push はしない。

#### コアの検証

```bash
nix develop -c cmake -S . -B build/core-debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/core-debug
```

`flatc` の版が違う環境では configure が失敗するのが正しい。

#### テストの検証

フェーズ A が同じツリーに入っていること。

```bash
nix develop -c cmake -S . -B build/debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/debug
nix develop -c ctest --test-dir build/debug --output-on-failure

nix develop -c cmake -S . -B build/sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=ON -DIMFB_BUILD_SAMPLE=OFF \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sanitize
nix develop -c ctest --test-dir build/sanitize --output-on-failure
```

#### サンプルの検証

フェーズ A が同じツリーに入っていること。完了はリンクまで。ウィンドウを開くことは自動条件にしない。開けた場合はその旨を報告する。

```bash
nix develop -c cmake -S . -B build/sample -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=OFF
nix develop -c cmake --build build/sample

nix develop -c cmake -S . -B build/sample-sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DIMFB_BUILD_TESTS=OFF -DIMFB_BUILD_SAMPLE=ON \
  -DIMFB_WARNINGS_AS_ERRORS=ON -DIMFB_ENABLE_SANITIZERS=ON
nix develop -c cmake --build build/sample-sanitize
```

#### 文書の完了

`README.md`、`README.ja.md`、`docs/architecture.md`、`docs/roadmap.md`、`CHANGELOG.md` が、未実装の機能を実装済みと書かず、この決定と食い違う古い文（インプレース禁止の説明のうち、deprecated を「書かない」とだけ読める箇所）を「present な deprecated は写す」に直す。`docs/decisions.md` とこのファイルは編集しない。

#### 監査の完了

編集しない。次を見る。所有権を超えた差分、SDL が `src/` や公開ヘッダに含まれていないこと、FetchContent のタグ、`ForceDefaults` と absent の区別、union の拒否、ドッキング無効、テスト名、サニタイザの有無。指摘は重大度つきで報告する。

### 8. リーダーの統合時

オーナーが `main` と push を許可したあとの作業であり、各ワーカーの完了条件には含めない。

1. 三つの実装を衝突なく載せる。
2. `CMakePresets.json` の `debug`、`sanitize`、`release` で `IMFB_BUILD_TESTS` と `IMFB_BUILD_SAMPLE` を ON にする。`sanitize` は `IMFB_ENABLE_SANITIZERS=ON` のまま。
3. `nix develop -c cmake --preset debug` と `--preset sanitize` で構成、ビルド、ctest を通す。
4. その結果をオーナーに示してから `main` と `origin` を操作する。

---

## English

### 1. Dependencies

Keep FetchContent in `cmake/imfb_dependencies.cmake`. M4 must be able to include that file under the Emscripten toolchain with the same tags. Link neither Nix `sdl3` nor Nix `flatbuffers`. Use Nix only for the `flatc` executable.

| Name | `GIT_REPOSITORY` | `GIT_TAG` | When |
| :--- | :--- | :--- | :--- |
| FlatBuffers | `https://github.com/google/flatbuffers.git` | `v25.12.19` | always |
| Dear ImGui | `https://github.com/ocornut/imgui.git` | `v1.93.1` | always |
| SDL | `https://github.com/libsdl-org/SDL.git` | `release-3.4.22` | only if `IMFB_BUILD_SAMPLE=ON` |

Set the cache variables listed in the Japanese section before `FetchContent_MakeAvailable`. `FLATBUFFERS_LIBCXX_WITH_CLANG=OFF` is required because the v25.12.19 default is ON. Build ImGui ourselves as `imfb_imgui` from `imgui.cpp`, `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp`, and `misc/cpp/imgui_stdlib.cpp`. Do not define `IMGUI_ENABLE_DOCKING`. Compile the two SDL backends only in `samples/sdl3`. Configure must `FATAL_ERROR` unless `flatc --version` contains `25.12.19`. Leave upstream LICENSE files in the fetch tree.

### 2. Targets

`imflatbuffers` becomes a STATIC library, C++20, extensions OFF, public include `include/`, and it links `flatbuffers` and `imfb_imgui` publicly. `imfb_tests` and `imfb_sample` exist only when their options are ON and their `CMakeLists.txt` files exist. Warnings-as-errors apply only to our targets. Sanitizers (`address,undefined`) apply to our targets and to the fetched `flatbuffers` static library, on both compile and link. Leave preset options OFF. Do not add install rules.

### 3. Public headers and behavior

The five headers and the signatures in the Japanese section are the whole public surface. Keep `version_string()` as `"0.1.0"`. `document.hpp` includes neither FlatBuffers, ImGui, nor SDL. `editor.hpp` may include `imgui.h`. `Document` is move-only and hides its implementation. Public functions do not throw. A failed call leaves the document unchanged. `value()` is valid only when `operator bool` is true.

`load` verifies the schema with `reflection::VerifySchemaBuffer` / `GetSchema`, then verifies the data buffer with `Verify` or `VerifySizePrefixed` according to `LoadOptions::size_prefixed`. There is no auto-detection. A 4-byte schema file identifier is checked when `check_identifier` is true. Union, vector-of-union, and fixed-length array fields fail the whole load with `UnsupportedType`. Nesting deeper than 64 fails with `DepthExceeded`. A successful load or `create_empty` is not dirty. `create_empty` makes the root table present and every root field absent.

Paths use `.` and decimal `[n]`. `fields("")` lists the root. Scalar, enum, and string getters succeed on absent fields and return the schema default (empty string for strings). `vector_size` on an absent vector succeeds with 0. `presence` is the only way to tell that from a present empty string or a present empty vector. Setters and `vector_resize` materialize an absent field. `vector_erase` and `vector_swap` on an absent vector or an out-of-range index return `TypeMismatch` or `UnknownPath` and leave the document unchanged. An unknown enumerator name returns `TypeMismatch` and leaves the document unchanged. Setting a scalar equal to its default keeps it present. `rebuild` uses a new `FlatBufferBuilder`, calls `ForceDefaults(true)`, and calls `AddElement` / `AddOffset` only for present fields. `clear` on a required field returns `RequiredField`. Mutations of `deprecated` fields return `ReadOnly`. Rebuild copies present deprecated values through and omits absent ones. Struct members cannot be cleared; the struct field as a whole can.

`rebuild()` does not change dirty or the baseline. `rebuild_and_commit()` swaps the baseline and clears dirty only on success. `revert()` restores the baseline. The sample calls `rebuild_and_commit()` at the end of any frame where `dirty()` is true, and from the Rebuild button. On failure it keeps the bytes, shows the error, and leaves dirty set.

`draw` requires an ImGui context, does not call `NewFrame` or `Render`, and does not begin the host window. Map types as in the Japanese section. Use `misc/cpp/imgui_stdlib.h` for strings. Show `(absent)` plus the default, with Set, and Clear for present fields except required ones. `table`, `string`, and `vector` always expose Set and Clear (no Clear when required). Deprecated fields use `BeginDisabled` and have neither button. Do not enable docking or multi-viewport.

### 4. Sample startup buffer and dialogs

The sample, not the library, builds the startup buffer through the public API, then `rebuild_and_commit()` so the window opens clean. Contents are in Japanese section 5: `title` `"Demo"`, `revision` 1, one `Item` (`id` 1, `name` `"Item"`, `kind` `Tool`, `enabled` true, `quantity` 1), `score` absent, `position` present at `(0, 0)`, `tags` present with one `"demo"` string, `children` absent, identifier `IMFB`, no size prefix. Generate `demo.bfbs` at build time with `flatc --binary --schema`. Do not commit `.bfbs`.

Dialogs are `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` with `allow_many` false and filters `bfbs`, `bin`, and `*`. The callback may run off the main thread. File IO and every `Document` call stay on the main thread. Define `SDL_MAIN_USE_CALLBACKS` before `<SDL3/SDL_main.h>`. Do not write `main`. Do not add an Emscripten branch.

### 5. Tests, order, and commands

The runner is hand-written. Do not fetch gtest, Catch2, or doctest. Linking `imflatbuffers` and including FlatBuffers headers is allowed. Put extra coverage schemas under `tests/schemas/` and compile them with `flatc`. Do not edit `schemas/demo.fbs`. The case names in Japanese section 6 must be printed on failure. Exit non-zero on failure.

Phase A is the core. Phase B is tests and the sample in parallel; their link step needs the core CMake and library in the same tree. Phase C is a read-only audit and the narrative docs, after A and B pass on one branch. Workers commit on their branches and do not merge to `main` or push. The verification commands in Japanese section 7 are normative. The sample gate is a successful link, including a sanitizer build, not a window launch. The docs worker updates the four narrative files plus `CHANGELOG.md` and does not edit this file or `docs/decisions.md`. The leader turns the presets ON only after the owner allows integration.
