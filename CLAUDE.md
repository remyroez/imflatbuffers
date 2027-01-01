# Claude Code Instructions

共通ルール、確定事項、役割分担は [`AGENTS.md`](./AGENTS.md) と [`docs/decisions.md`](./docs/decisions.md) に従う。

Claude Code はメイン実装担当である。リフレクションによる走査とバッファ再構築は `claude-opus-5-6` / `high`、SDL3 サンプルと Emscripten 結合は `claude-sonnet-5-6` / `high` を基準にする。準備ツリーにはエディタ実装がまだない。依頼された範囲より先の機能を足さない。
