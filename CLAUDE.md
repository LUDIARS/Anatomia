# Anatomia — Claude Code ルール

## プロジェクト概要

Anatomia はコード解析 × 決定的キャッシュで AI のクリーンなコード生成を支える
建築規約オラクル（LUDIARS、略称 **`An`**）。

重心は **supply → verify** ループ。content-addressed な正規化 Merkle-AST（関数粒度）→
KG 派生ビュー → ドメイン検出 → コード↔仕様リンク → 5 ゲート検証 のパイプライン。

- 詳細設計: [`DESIGN.md`](./DESIGN.md)
- 解析手順: [`spec/feature/analysis-procedure.md`](./spec/feature/analysis-procedure.md)
- MCP 不要で CLI から回す手順: `anatomia-analyze` スキル

## ブランチ + PR 運用

すべての変更は feat ブランチで行い、Revisor の local PR
(`node <LUDIARS_ROOT>/Revisor/src/cli.mjs pr submit ...` または Concordia の
`POST /v1/prs/local`) で提出する。審査 (登録テスト・情報漏洩・Anatomia・セキュリティ) に
通れば自動マージされ、GitHub への公開は Revisor の GitHub App が行う。
`gh pr create` / `gh pr merge` など GitHub PR の手順は使わない。main 以外のブランチを
GitHub へ直接 push しない。main 直 push 禁止。AI 実装は 1 PR に集約する。
指摘があれば修正 → 再提出し、マージまで同じ流れで続ける。人間の判断が要る事項だけを
ask / human-command / human-wait で上げる。

### 例外: C++ 移行 (`native/`)

C++ 移行 ([`spec/plan/cpp-migration.md`](./spec/plan/cpp-migration.md)) が終わるまでの間、その作業に限り
GitHub の PR で進める (2026-12-22 に利用者が決定)。

- `duet/<話題>`・`cpp/<番号>-<話題>` と統合ブランチ `feat/cpp-native` は GitHub へ直接 push してよい。
- 担当の PR の base は `feat/cpp-native`。担当は自分の PR をマージしない。
- `main` への push は今までどおり禁止。`main` への PR をマージするのは利用者だけ。
- `main` に入れる前に、本社 PC で Revisor の登録テストを回す。

## コード規約

共通規約は `coding-conventions` スキル（= `AIFormat/RULE_CODE.md`）を正本とする。
以下は Anatomia 固有の上書き / 追加。

### SRP とレイヤ境界

`src/` は責務ごとのレイヤに分割されている（`dag` / `graph` / `spec` / `domains` /
`supply` / `dynamic` / `integral` / `review` / `patterns` / `screens` / `modules` /
`scenes` / `project` / `cache` / `cost` / `branch` / `fs` / `providers` / `plugins` /
`adapters` / `web-cache` 等）。`screens` は静的な画面構成（UI 画面の検出・構成・遷移）
で、`scenes`（動的なシーンステート）とは別レイヤ。

- 新機能は既存レイヤのいずれかに属させる。レイヤ境界を越えた依存を作らない。
- 新しいトップレベルレイヤを足すのは、既存のどこにも属さない新しい責務が
  生まれたときだけ。安易にディレクトリを切らず、まず既存レイヤを検討する。
- ファイルは単一責任で分割する（SRP）。肥大化したら同レイヤ内で分ける。

### ビルドとテスト

```sh
npm run build      # tsc → dist/（CLI/MCP は dist/ をロード）
npm run typecheck  # tsc --noEmit
npm test           # vitest run
```

コード変更後は `npm run typecheck` で型を確認し、PR 前に `npm test` を全通させる。

### CLI / MCP

`bin/anatomia.mjs` / `bin/anatomia-mcp.mjs` は `dist/` を読む。
**コード変更後は `npm run build` が必須**（古い `dist/` をそのまま実行しない）。

### テストの置き場

- 各モジュール隣の `__tests__/` ディレクトリ、ファイル名は `*.test.ts`。
- 外部 API / ファイルシステムへの実依存はテストに持ち込まない（hermetic が原則）。

### spec/ の構成

`spec/` は用途別に整理する。現行の分類は `architecture` / `data` / `domains` /
`feature` / `interface` / `plan` / `setup` / `tasks` / `test` / `ux`。
`spec/README.md` を入口とし、既存分類で表せる資料のために独自フォルダを増やさない。
この一覧は現在の構成説明であり、CI が全分類を自動強制しているという意味ではない。

## 参照

- `anatomia-analyze` スキル — MCP 不要で CLI 経由解析（supply→verify）
- `coding-conventions` スキル — LUDIARS 共通コード規約
- [[project_anatomia]] — メモリ上のプロジェクトコンテキスト
