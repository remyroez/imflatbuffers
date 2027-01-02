# Claude Code Instructions

共通ルール、確定事項、役割分担は [`AGENTS.md`](./AGENTS.md)、[`docs/decisions.md`](./docs/decisions.md)、および公開 API の正である [`include/imflatbuffers.h`](./include/imflatbuffers.h) に従う。

Claude Code はメイン実装担当である。コア（リフレクション走査・バッファ再構築・ImGui 描画）は `claude-opus-5-6` / `high`、SDL3 サンプルと Emscripten 結合は `claude-sonnet-5-6` / `high` を基準にする。依頼された範囲と所有ファイルを守り、範囲外の機能を足さない。
