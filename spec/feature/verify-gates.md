# feature: verify — 5 ゲート検証パイプライン

## 目的

AI が生成した diff を、その codebase の grain（ドメイン・ルール・仕様・結合・慣習）に
逆らっていないか **5 ゲート**で検証する。supply→verify ループの「生成後」側。

## 振る舞い

入口は `buildVerdict(ctx, diff, targetPath?, opts?)`（`src/core.ts`）。diff を言語判定して
正しい文法でパース → 変更関数を抽出 → Anchor ID 付与 → `verify(diffInput, gates)`
（`src/supply/verify.ts`）。

`buildDefaultGates`（`src/supply/verify.ts`）が並べる 5 ゲートと重大度：

| # | ゲート名 | 重大度 | 内容（実装） |
|---|---|---|---|
| 1 | `rule_conformance` | **block** | 適用ルール（global ∪ domain）の述語違反が変更集合に交差したら fail（`gates/rule_conformance.ts`） |
| 2 | `duplication` | **block** | 変更コードが既存ドメインカードに似すぎ（cosine ≥ 既定 0.85）=ドメイン再発明を flag（`gates/duplication.ts`、embedding はここだけ flag として使用） |
| 3 | `spec_linkage` | warn →（strict 時）block | 変更関数が spec 節にリンクしない孤児を flag（`gates/spec_linkage.ts`） |
| 4 | `coupling_delta` | warn | 変更関数の結合/共有状態 fan-in がリポ自身の上位パーセンタイルを超え、かつ base 比で増加したら flag（codebase 相対、`gates/coupling_delta.ts`） |
| 5 | `convention_drift` | warn | 命名 case 様式・共通 affix が兄弟コードから乖離したら flag（LLM 不使用・構造的、`gates/convention_drift.ts`）。1 語の小文字（`size`）は camelCase と snake_case の両方に合うと見なし、コンストラクタは対象にしない |

`convention_drift` の例外: `.tsx` / `.jsx` の PascalCase 関数は **JSX コンポーネント**と
みなし、慣習の採掘対象からも flag 対象からも外す（小文字タグは DOM 要素になるため
PascalCase は言語要件であり、ローカル慣習ではない）。ただし兄弟が全てコンポーネントで
採掘対象が空になる場合は、慣習ゼロで素通しせず兄弟全体にフォールバックする。

`spec_linkage` / `coupling_delta` の例外: **テストコード**（`__tests__/` 配下または
`*.test.*` / `*.spec.*` ファイル、`gates/types.ts` の `isTestFilePath`）の関数は
flag 対象から外す。テストは spec 節を「実装」するのではなく検証する側であり、
`it()`/`describe()` クロージャは設計上多数のヘルパ・アサーションを呼ぶため、
孤児判定・結合度はアーキテクチャ信号にならない（`review/pr-diff.ts` の
changedOrphans も同じ `isTestFilePath` を共有し、境界が二重定義で乖離しないようにする）。

## Verdict（出力）

`verify()` は `Verdict { pass, gates: GateResult[], anchors, suggestion }` を返す。

- `pass` = **すべての block ゲートが pass**。warn ゲートの失敗は verdict を落とさず、
  per-gate 結果と `suggestion`（`[BLOCK …]` / `[warn …]` プレフィックス付き）に出る。
- CLI `verify` は block 失敗で **exit 1**（クリーンコード生成ループのゲート）。

## プロバイダ有無

- `opts.providers` あり: 実 embedder + LLM 蒸留カードで duplication が実際に再発明を flag。
  `opts.cardCache`（content-keyed）で繰り返し verify でも LLM をスキップ。
- なし: zero-vector mock embed + カード無し → duplication は pass（hermetic 既定。テスト/CLI 単発）。

## 付随ゲート: plan_conformance（advisory）

`verify --plan` を渡したときだけ、5 ゲートに加えて `plan_conformance` が **diff 全体に対して
1 回**走る（5 ゲートはファイル単位で走るが、conformance は全 plan item を見て初めて
「計画外」と言えるため）。advisory なので `verdict.pass` には寄与せず、
`suggestion` に `[warn plan_conformance]` として出る。詳細は
[feature/domain-plan.md](./domain-plan.md)。

## 入れ子が深すぎるファイル

構文木の深さには上限がある（`MAX_SYNTAX_DEPTH`、`src/dag/parser.ts`。手書きのコードは 100 に届かない）。
超えたファイルは関数を読めないので、次のように扱う。ほかのファイルの検査は続ける。

- 解析対象の拡張子のソース: `rule_conformance` を **block で fail** にし、調べていないことを `suggestion` に書く
- JSON やテキストなどのデータ: 関数を持たないので pass
- `analyze` は警告を出してそのファイルを飛ばす。`code-check` は「構文を読み切れていない」一覧に入れる

## 入力経路

- CLI `verify`（stdin から diff、→ interface/cli.md）
- MCP `anatomia.verify`（→ interface/mcp.md）
- web `POST /api/verify`（warm harness、→ interface/web.md）

## 関連

- [feature/domain-detection.md](./domain-detection.md)、[feature/spec-linkage.md](./spec-linkage.md)
- [feature/context-supply.md](./context-supply.md)（生成前の対）
