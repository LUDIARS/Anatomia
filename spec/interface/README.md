---
title: Anatomia の API の一覧
type: interface
service: anatomia
domain: delivery-surface
---

# Anatomia の API の一覧

Anatomia の外から呼ばれる口の全部を載せる。書き方は AIFormat の `FORMAT_API.md` に従う。

| 文書 | 内容 |
|---|---|
| [common.md](./common.md) | サービス間の操作の共通の決まり。認証、エラー、大きさ、共通の単位 `analysis` |
| [scene-graph.md](./scene-graph.md) | シーングラフの読み取りと保存 |
| [analysis.md](./analysis.md) | 解析と、解析結果の読み取り |
| [harness.md](./harness.md) | 作業の前後に使う、文脈、計画、差分の確かめ |
| [authoring.md](./authoring.md) | ドメインの案と承認、確かめ方の案、作業の登録 |
| [web.md](./web.md)、[cli.md](./cli.md)、[mcp.md](./mcp.md) | 今ある HTTP、CLI、MCP の動き |
| [augur-bridge.md](./augur-bridge.md) | Anatomia から Augur を呼ぶ形 |

## 表の読み方

- 口が「画面の `POST …`」の操作は、Anatomia の画面からだけ呼ぶ ([画面からの操作](./common.md#画面からの操作))。
- 「サービス間の操作」は、C++ 版の常駐に足す目標の口である。番号は仮の割り当てで ([common.md](./common.md#番号))、
  どこまで実装したかは同じ文書の「[進み具合](./common.md#進み具合)」に書く。
- 「今ある口」の `チェーン (運び方は未確定)` は、解析、git、LLM、ほかのサービスを待つので、これからチェーンにする口を示す。
  名前は、移る先の操作の定義につながる。今は、終わるまで答えないか、202 を返して問い合わせを待つ。
- `waitMs` と `timeoutMs` は、これからの宣言であり、今の口には時間の上限が無い。`単発` の 1000 も目標とする。
- `見つからない` は、公開のリポジトリの中に呼ぶ所が無いことを示す (2026-12-25 に確認)。非公開のリポジトリは見ていない。
- `hook` は、作業の前後に動く、Anatomia の外の小さなプログラムを指す。
- 次の口は `単発` とするが、今は内容が変わると解析を待つ。C++ 版では、解析を待たずに前の解析結果で答え、古いことを
  応答に付ける: `project.summary.read` (初めてのとき)、`source.content.read`、`source.viewer.launch`、`trace.active.read`、
  `trace.where.read`。`project.branch.list` は git の ref の一覧を読むだけなので `単発` とし、上限を 5 秒とする。

## サービス間の操作 (22)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`scene.graph.read`](./scene-graph.md#scenegraphread) | サービス間 transport `0x0a01` | チェーン | 1000 / 900000 | なし | `praeforma` |
| [`scene.graph.sync`](./scene-graph.md#scenegraphsync) | サービス間 transport `0x0a02` | チェーン | 1000 / 900000 | あり | `praeforma`、`browser` |
| [`project.register`](./web.md#プロジェクト管理manager-モードのみ) | サービス間 transport `0x0a03` | 単発 | 1000 / - | あり | `revisor`、`browser` |
| [`project.analysis.run`](./analysis.md#projectanalysisrun) | サービス間 transport `0x0a04` | チェーン | 1000 / 900000 | あり | `revisor`、`concordia`、`browser` |
| [`project.view.prepare`](./analysis.md#projectviewprepare) | サービス間 transport `0x0a05` | チェーン | 1000 / 1200000 | あり | `concordia`、`browser` |
| [`project.view.read`](./analysis.md#projectviewread) | サービス間 transport `0x0a06` | チェーン | 1000 / 900000 | なし | `browser`、`concordia` |
| [`domain.map.read`](./analysis.md#domainmapread) | サービス間 transport `0x0a07` | チェーン | 1000 / 900000 | なし | `praeforma` |
| [`code.graph.select`](./analysis.md#codegraphselect) | サービス間 transport `0x0a08` | チェーン | 1000 / 900000 | なし | `praeforma` |
| [`code.symbol.search`](./analysis.md#codesymbolsearch) | サービス間 transport `0x0a09` | チェーン | 1000 / 900000 | なし | `concordia` |
| [`context.bundle.read`](./harness.md#contextbundleread) | サービス間 transport `0x0a0a` | チェーン | 1000 / 900000 | なし | `concordia` |
| [`task.plan.create`](./harness.md#taskplancreate) | サービス間 transport `0x0a0b` | チェーン | 1000 / 900000 | あり | `concordia` |
| [`change.verify`](./harness.md#changeverify) | サービス間 transport `0x0a0c` | チェーン | 1000 / 1200000 | なし | 未確定 (今は作業の後の hook) |
| [`change.review.run`](./harness.md#changereviewrun) | サービス間 transport `0x0a0d` | チェーン | 1000 / 1500000 | なし | `revisor`、`augur` |
| [`integral.search`](./harness.md#integralsearch) | サービス間 transport `0x0a0e` | チェーン | 1000 / 900000 | なし | まだ無い |
| [`corpus.search`](./harness.md#corpussearch) | 画面の `POST /api/operations/corpus.search` | チェーン | 1000 / 300000 | なし | `browser` |
| [`domain.draft.propose`](./authoring.md#domaindraftpropose) | 画面の `POST /api/operations/domain.draft.propose` | チェーン | 1000 / 900000 | なし | `browser` |
| [`domain.orphan.propose`](./authoring.md#domainorphanpropose) | 画面の `POST /api/operations/domain.orphan.propose` | チェーン | 1000 / 1500000 | なし | `browser` |
| [`domain.change.apply`](./authoring.md#domainchangeapply) | 画面の `POST /api/operations/domain.change.apply` | チェーン | 1000 / 1800000 | あり | `browser` |
| [`domain.organization.propose`](./authoring.md#domainorganizationpropose) | 画面の `POST /api/operations/domain.organization.propose` | チェーン | 1000 / 900000 | なし | `browser` |
| [`spec.link.ratify`](./authoring.md#speclinkratify) | 画面の `POST /api/operations/spec.link.ratify` | チェーン | 1000 / 900000 | あり | まだ無い |
| [`test.suggestion.create`](./authoring.md#testsuggestioncreate) | 画面の `POST /api/operations/test.suggestion.create` | チェーン | 1000 / 900000 | なし | `browser` |
| [`refactoring.task.issue`](./authoring.md#refactoringtaskissue) | 画面の `POST /api/operations/refactoring.task.issue` | チェーン | 1000 / 120000 | あり | `browser` |

## 今ある口: HTTP (93)

`anatomia web` の既定の port は 4200。チェーンにするものが 39、単発のままのものが 54 ある。

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`usage.report.read`](./web.md#キャッシュ--コスト--トレース) | `GET /api/request-usage` | 単発 | 1000 / - | なし | 見つからない |
| [`project.list.read`](./web.md#プロジェクト管理manager-モードのみ) | `GET /api/projects` | 単発 | 1000 / - | なし | `browser`、`concordia` |
| [`project.analysis.jobs`](./web.md#プロジェクト管理manager-モードのみ) | `GET /api/analyze-jobs` | 単発 | 1000 / - | なし | `browser` |
| [`project.analysis.run`](./analysis.md#projectanalysisrun) | `POST /api/projects` | チェーン (運び方は未確定) | 1000 / 900000 | あり | `browser` |
| [`project.unregister`](./web.md#プロジェクト管理manager-モードのみ) | `DELETE /api/projects/:id` | 単発 | 1000 / - | あり | `browser` |
| [`project.spec-config.read`](./web.md#per-project-データ) | `GET /api/projects/:id/spec-config` | 単発 | 1000 / - | あり | `browser` |
| [`project.spec-config.write`](./web.md#per-project-データ) | `PUT /api/projects/:id/spec-config` | 単発 | 1000 / - | あり | `browser` |
| [`project.analysis.run`](./analysis.md#projectanalysisrun) | `POST /api/projects/:id/analyze` | チェーン (運び方は未確定) | 1000 / 900000 | あり | `browser` |
| [`organization.page.read`](./web.md#domain-organization-と-knowledge) | `GET /domain-organization/:id` | 単発 | 1000 / - | なし | `browser` |
| [`domain.map.read`](./analysis.md#domainmapread) | `GET /api/projects/:id/domain-organization` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `praeforma`、`browser` |
| [`knowledge.status.read`](./web.md#domain-organization-と-knowledge) | `GET /api/projects/:id/knowledge/status` | 単発 | 1000 / - | なし | 見つからない |
| [`knowledge.migration.plan`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/knowledge/migration/plan` | 単発 | 1000 / - | なし | 見つからない |
| [`knowledge.migration.apply`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/knowledge/migration/apply` | 単発 | 1000 / - | あり | 見つからない |
| [`domain.organization.propose`](./authoring.md#domainorganizationpropose) | `POST /api/projects/:id/domain-organization/proposals/spec` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`domain.organization.propose`](./authoring.md#domainorganizationpropose) | `POST /api/projects/:id/domain-organization/proposals/assignment` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`organization.reconciliation.propose`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/domain-organization/proposals/reconciliation` | 単発 | 1000 / - | なし | 見つからない |
| [`organization.review-note.propose`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/domain-organization/proposals/review-notes` | 単発 | 1000 / - | なし | `concordia` |
| [`organization.domain.approve`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/domain-organization/gate-a` | 単発 | 1000 / - | あり | `browser` |
| [`domain.change.apply`](./authoring.md#domainchangeapply) | `POST /api/projects/:id/domain-organization/gate-b` | チェーン (運び方は未確定) | 1000 / 1800000 | あり | `browser` |
| [`domain.change.apply`](./authoring.md#domainchangeapply) | `POST /api/projects/:id/domain-organization/gate-c` | チェーン (運び方は未確定) | 1000 / 1800000 | あり | 見つからない |
| [`project.summary.read`](./web.md#per-project-データ) | `GET /api/projects/:id/summary` | 単発 | 1000 / - | なし | `browser` |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/hotspots` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/spec-links` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/domains` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `concordia` |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/review` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/vis-data` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/spec-links/candidates` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`spec.link.ratify`](./authoring.md#speclinkratify) | `POST /api/projects/:id/spec-links/ratify` | チェーン (運び方は未確定) | 1000 / 900000 | あり | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/branch-diff` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`project.branch.list`](./web.md#per-project-データ) | `GET /api/projects/:id/branches` | 単発 | 1000 / - | なし | `browser` |
| [`domain.map.read`](./analysis.md#domainmapread) | `GET /api/projects/:id/domain-view` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `praeforma` |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/source-view/candidates` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`source.content.read`](./web.md#ドメインのコードを見るtela--web) | `GET /api/projects/:id/source-view/content` | 単発 | 1000 / - | なし | `browser` |
| [`source.viewer.status`](./web.md#ドメインのコードを見るtela--web) | `GET /api/projects/:id/source-view/status` | 単発 | 1000 / - | なし | `browser` |
| [`source.viewer.launch`](./web.md#ドメインのコードを見るtela--web) | `POST /api/projects/:id/source-view/launch` | 単発 | 1000 / - | あり | `browser` |
| [`integral.search`](./harness.md#integralsearch) | `POST /api/integral` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/modules` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/access-patterns` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`scene.page.read`](./web.md#per-project-データ) | `GET /scene-knowledge/:id` | 単発 | 1000 / - | なし | `browser` |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/screens` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`scene.graph.read`](./scene-graph.md#scenegraphread) | `GET /api/projects/:id/scenes` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `praeforma`、`browser` |
| [`scene.graph.sync`](./scene-graph.md#scenegraphsync) | `POST /api/projects/:id/scenes/sync` | チェーン (運び方は未確定) | 1000 / 900000 | あり | `browser` |
| [`project.view.prepare`](./analysis.md#projectviewprepare) | `POST /api/projects/:id/prepare-web-cache` | チェーン (運び方は未確定) | 1000 / 1200000 | あり | `browser` |
| [`project.view.jobs`](./web.md#準備済みの束web-cache) | `GET /api/prepare-jobs` | 単発 | 1000 / - | なし | `browser` |
| [`map.domains.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/map/domains` | 単発 | 1000 / - | なし | 見つからない |
| [`map.functions.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/map/functions/:domainId` | 単発 | 1000 / - | なし | 見つからない |
| [`map.function.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/map/function/:anchor` | 単発 | 1000 / - | なし | 見つからない |
| [`view.manifest.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/web/manifest` | 単発 | 1000 / - | なし | `browser` |
| [`corpus.search`](./harness.md#corpussearch) | `POST /api/projects/:id/web/search` | チェーン (運び方は未確定) | 1000 / 300000 | なし | `browser` |
| [`view.graph-slice.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/web/graph-slice/:mode/:key` | 単発 | 1000 / - | なし | `browser` |
| [`view.bundle.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/web/:view` | 単発 | 1000 / - | なし | `browser` |
| [`view.scene.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/scene-view` | 単発 | 1000 / - | なし | 見つからない |
| [`view.entrypoint.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/entrypoint-graph` | 単発 | 1000 / - | なし | 見つからない |
| [`view.entrypoint.one`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/entrypoint-graph/:entryId` | 単発 | 1000 / - | なし | 見つからない |
| [`view.business-domain.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/business-domain-view` | 単発 | 1000 / - | なし | `browser`、`concordia` |
| [`view.program-domain.read`](./web.md#準備済みの束web-cache) | `GET /api/projects/:id/program-domain-view` | 単発 | 1000 / - | なし | `browser`、`concordia` |
| [`refactoring.task.issue`](./authoring.md#refactoringtaskissue) | `POST /api/projects/:id/refactoring-tasks` | チェーン (運び方は未確定) | 1000 / 120000 | あり | `browser` |
| [`adjust.model.read`](./web.md#domain-organization-と-knowledge) | `GET /api/projects/:id/adjust/model` | 単発 | 1000 / - | なし | `browser` |
| [`adjust.domain`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/adjust/domain` | 単発 | 1000 / - | なし | `browser` (廃止ずみ、必ず 410) |
| [`adjust.module`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/adjust/module` | 単発 | 1000 / - | なし | `browser` (廃止ずみ、必ず 410) |
| [`adjust.scene`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/adjust/scene` | 単発 | 1000 / - | なし | `browser` (廃止ずみ、必ず 410) |
| [`adjust.domain-organization`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/adjust/domain-organization` | 単発 | 1000 / - | なし | `browser` (廃止ずみ、必ず 410) |
| [`adjust.retune`](./web.md#domain-organization-と-knowledge) | `POST /api/projects/:id/adjust/retune` | 単発 | 1000 / - | なし | `browser` (廃止ずみ、必ず 410) |
| [`test.suggestion.create`](./authoring.md#testsuggestioncreate) | `POST /api/projects/:id/test-suggestions` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`task.plan.create`](./harness.md#taskplancreate) | `POST /api/plan` | チェーン (運び方は未確定) | 1000 / 900000 | あり | `concordia`、hook |
| [`domain-map.search`](./web.md#ドメインの索引project-をまたぐ) | `GET /api/domain-map/search` | 単発 | 1000 / - | なし | `concordia`、hook |
| [`domain-map.read`](./web.md#ドメインの索引project-をまたぐ) | `GET /api/domain-map/:project` | 単発 | 1000 / - | なし | 見つからない |
| [`domain.draft.list`](./web.md#人間承認付きドメイン発見) | `GET /api/projects/:id/flow/drafts` | 単発 | 1000 / - | なし | 見つからない |
| [`domain.draft.propose`](./authoring.md#domaindraftpropose) | `POST /api/projects/:id/flow/draft` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`domain.change.apply`](./authoring.md#domainchangeapply) | `POST /api/projects/:id/flow/apply` | チェーン (運び方は未確定) | 1000 / 1800000 | あり | `browser` |
| [`domain.draft.list-dir`](./web.md#人間承認付きドメイン発見) | `GET /api/flow/drafts` | 単発 | 1000 / - | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/projects/:id/flow/orphans` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `browser` |
| [`domain.orphan.propose`](./authoring.md#domainorphanpropose) | `POST /api/projects/:id/flow/orphan-proposals` | チェーン (運び方は未確定) | 1000 / 1500000 | なし | `browser` |
| [`domain.change.apply`](./authoring.md#domainchangeapply) | `POST /api/projects/:id/flow/orphan-apply` | チェーン (運び方は未確定) | 1000 / 1800000 | あり | `browser` |
| [`domain.draft.propose`](./authoring.md#domaindraftpropose) | `POST /api/flow/draft` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`cache.analysis.read`](./web.md#キャッシュ--コスト--トレース) | `GET /api/analysis-cache` | 単発 | 1000 / - | なし | 見つからない |
| [`cache.stats.read`](./web.md#キャッシュ--コスト--トレース) | `GET /api/cache-stats` | 単発 | 1000 / - | なし | `browser`、`concordia` |
| [`cost.feed.write`](./web.md#キャッシュ--コスト--トレース) | `POST /api/cost-feed` | 単発 | 1000 / - | あり | `concordia` |
| [`cost.feed.read`](./web.md#キャッシュ--コスト--トレース) | `GET /api/cost-feed` | 単発 | 1000 / - | なし | `browser` |
| [`change.verify`](./harness.md#changeverify) | `POST /api/verify` | チェーン (運び方は未確定) | 1000 / 1200000 | なし | hook |
| [`context.bundle.read`](./harness.md#contextbundleread) | `GET /api/context` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `concordia`、hook |
| [`code.graph.select`](./analysis.md#codegraphselect) | `GET /api/graph` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `praeforma`、`concordia` |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/metrics` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`project.view.read`](./analysis.md#projectviewread) | `GET /api/domains` | チェーン (運び方は未確定) | 1000 / 900000 | なし | 見つからない |
| [`trace.timeline.read`](./web.md#キャッシュ--コスト--トレース) | `GET /api/trace/timeline` | 単発 | 1000 / - | なし | 見つからない |
| [`trace.active.read`](./web.md#キャッシュ--コスト--トレース) | `GET /api/trace/active` | 単発 | 1000 / - | なし | 見つからない |
| [`trace.where.read`](./web.md#キャッシュ--コスト--トレース) | `GET /api/trace/where` | 単発 | 1000 / - | なし | 見つからない |
| [`panel.page.read`](./web.md#静的--解析系-read) | `GET /` | 単発 | 1000 / - | なし | `browser` |
| [`panel.asset.domain-view`](./web.md#静的--解析系-read) | `GET /domain-view-logic.js` | 単発 | 1000 / - | なし | `browser` |
| [`panel.asset.web-views`](./web.md#静的--解析系-read) | `GET /web-views-logic.js` | 単発 | 1000 / - | なし | `browser` |
| [`panel.asset.deeplink`](./web.md#静的--解析系-read) | `GET /deeplink-logic.js` | 単発 | 1000 / - | なし | `browser` |
| [`panel.asset.source-view`](./web.md#静的--解析系-read) | `GET /source-view-logic.js` | 単発 | 1000 / - | なし | `browser` |
| [`panel.asset.source-view-panel`](./web.md#静的--解析系-read) | `GET /source-view-panel.js` | 単発 | 1000 / - | なし | `browser` |

## 今ある口: CLI (25)

`チェーン` の 1000 / … は、常駐に頼む形になったときの値である。今の CLI は、自分のプロセスの中で解析する。

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`change.verify`](./harness.md#changeverify) | `anatomia verify` | チェーン (運び方は未確定) | 1000 / 1200000 | なし | hook、`cli` |
| [`context.bundle.read`](./harness.md#contextbundleread) | `anatomia context` | チェーン (運び方は未確定) | 1000 / 900000 | なし | hook、`cli` |
| [`context.bundle.read`](./harness.md#contextbundleread) | `anatomia where` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `augur`、`cli` |
| [`code.symbol.search`](./analysis.md#codesymbolsearch) | `anatomia find` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `augur`、`cli` |
| [`code.graph.select`](./analysis.md#codegraphselect) | `anatomia callers` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `augur`、`cli` |
| [`code.graph.select`](./analysis.md#codegraphselect) | `anatomia callees` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `cli` |
| [`project.view.read`](./analysis.md#projectviewread) | `anatomia review` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `cli` |
| [`cli.spec-review`](./cli.md#サブコマンド) | `anatomia spec-review` | 単発 | 1000 / - | なし | `cli` |
| [`project.view.read`](./analysis.md#projectviewread) | `anatomia domain-review` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `cli` |
| [`change.review.run`](./harness.md#changereviewrun) | `anatomia pr-review` | チェーン (運び方は未確定) | 1000 / 1500000 | なし | `revisor`、`augur` |
| [`project.analysis.run`](./analysis.md#projectanalysisrun) | `anatomia project` | チェーン (運び方は未確定) | 1000 / 900000 | あり | `revisor`、`cli` |
| [`project.view.prepare`](./analysis.md#projectviewprepare) | `anatomia export-graph` | チェーン (運び方は未確定) | 1000 / 1200000 | あり (指定したファイル) | `cli` |
| [`cli.web`](./cli.md#サブコマンド) | `anatomia web` | 単発 | 1000 / - | 常駐を始める | `excubitor` |
| [`cli.cache-stats`](./cli.md#サブコマンド) | `anatomia cache-stats` | 単発 | 1000 / - | なし | `cli` |
| [`integral.search`](./harness.md#integralsearch) | `anatomia integral` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `cli` |
| [`domain.draft.propose`](./authoring.md#domaindraftpropose) | `anatomia domains` | チェーン (運び方は未確定) | 1000 / 900000 | あり (`draft`、`reconstruct`) | `augur` (`domains program`)、`cli` |
| [`cli.trace`](./cli.md#サブコマンド) | `anatomia trace` | 単発 | 1000 / - | あり (`plan` はファイルを書く) | `cli` |
| [`project.view.read`](./analysis.md#projectviewread) | `anatomia screens` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `cli` |
| [`scene.graph.read`](./scene-graph.md#scenegraphread) | `anatomia scenes` | チェーン (運び方は未確定) | 1000 / 900000 | なし (解析の使い回しだけ) | `cli` |
| [`project.view.read`](./analysis.md#projectviewread) | `anatomia entrypoints` | チェーン (運び方は未確定) | 1000 / 900000 | なし | `augur`、`cli` |
| [`cli.knowledge`](./cli.md#サブコマンド) | `anatomia knowledge` | 単発 | 1000 / - | なし | `cli` |
| [`spec.link.ratify`](./authoring.md#speclinkratify) | `anatomia links` | チェーン (運び方は未確定) | 1000 / 900000 | あり (`ratify`) | `cli` |
| [`task.plan.create`](./harness.md#taskplancreate) | `anatomia plan` | チェーン (運び方は未確定) | 1000 / 900000 | あり | hook、`cli` |
| [`cli.map`](./cli.md#サブコマンド) | `anatomia map` | 単発 | 1000 / - | なし | `cli` |
| [`cli.code-check`](./cli.md#サブコマンド) | `anatomia code-check` | 単発 | 1000 / - | なし | `revisor`、`cli` |

## 今ある口: MCP (17)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`mcp.map.domains`](./mcp.md#ツール一覧) | `anatomia.map.domains` | 単発 | 1000 / - | なし | AI の host |
| [`mcp.map.functions`](./mcp.md#ツール一覧) | `anatomia.map.functions` | 単発 | 1000 / - | なし | AI の host |
| [`mcp.map.function`](./mcp.md#ツール一覧) | `anatomia.map.function` | 単発 | 1000 / - | なし | AI の host |
| [`context.bundle.read`](./harness.md#contextbundleread) | `anatomia.context` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`change.verify`](./harness.md#changeverify) | `anatomia.verify` | チェーン (運び方は未確定) | 1000 / 1200000 | なし | AI の host |
| [`context.bundle.read`](./harness.md#contextbundleread) | `anatomia.where` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`code.symbol.search`](./analysis.md#codesymbolsearch) | `anatomia.find` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`code.graph.select`](./analysis.md#codegraphselect) | `anatomia.callers` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`code.graph.select`](./analysis.md#codegraphselect) | `anatomia.callees` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`code.graph.select`](./analysis.md#codegraphselect) | `anatomia.impact` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`domain.organization.propose`](./authoring.md#domainorganizationpropose) | `anatomia.domains.suggest` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`scene.graph.read`](./scene-graph.md#scenegraphread) | `anatomia.scenes` | チェーン (運び方は未確定) | 1000 / 900000 | なし | AI の host |
| [`mcp.knowledge.status`](./mcp.md#ツール一覧) | `anatomia.knowledge.status` | 単発 | 1000 / - | なし | AI の host |
| [`mcp.knowledge.migration.plan`](./mcp.md#ツール一覧) | `anatomia.knowledge.migration.plan` | 単発 | 1000 / - | なし | AI の host |
| [`mcp.projects.list`](./mcp.md#ツール一覧) | `anatomia.projects.list` | 単発 | 1000 / - | なし | AI の host |
| [`mcp.projects.add`](./mcp.md#ツール一覧) | `anatomia.projects.add` | 単発 | 1000 / - | あり | AI の host |
| [`project.analysis.run`](./analysis.md#projectanalysisrun) | `anatomia.projects.analyze` | チェーン (運び方は未確定) | 1000 / 900000 | あり | AI の host |
