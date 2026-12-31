# interface: Web サーバ HTTP API（管理パネル + warm harness）

`anatomia web --port <n>`（既定 4200）→ `src/adapters/web/server.ts`（Hono）。常駐 HTTP。
ProjectManager を背後に持つ（multi-project）か bare AnalysisContext（single-project）で起動。
プロジェクト管理を必要とするルートでは、単一コンテキストで 501 を返すものがある。

実装は `src/adapters/web/server.ts`、`request-usage.ts` と `routes/` に分かれる。
[実装から生成した台帳](#ルート台帳)でメソッド・パス・状態コードから定義元を引ける。

口の全部と、これからの形は [API の一覧](./README.md)にある。この文書は、今ある HTTP の口の動きを書く。

## 共通の動き

| 項目 | 今の動き |
|---|---|
| 認証 | `ANATOMIA_WEB_TOKEN` があるとき、GET / HEAD / OPTIONS 以外に `Authorization: Bearer` を求め、違えば 401。読む口は、設定にかかわらず開いている。loopback の外で待ち受けるには token が要る |
| 呼び出し元の名前 | `X-Anatomia-Caller` を付けると、`GET /api/request-usage` の集計に名前が出る。認証には使わない |
| 大きさ | 要求の本文に上限が無い (`/api/domain-map/search` の `q` だけ 4096 文字)。応答にも上限が無い |
| 時間 | 時間の上限が無い。内容が変わっていれば、解析が終わるまで答えない |
| エラー | 基本は `{ error: 文 }`。`error` が決まった語のもの、`{ ok: false, reason, message }`、本文だけの 500 が混ざる。文の中身で見分けない |
| project が無い | 404。ただし `/api/graph`、`/api/metrics`、`/api/domains`、`/api/trace/*` は 500 の本文だけの文になる。解析の失敗も 404 になる口がある。この 2 点は [#32](https://github.com/LUDIARS/Anatomia/pull/32) で直し、未登録は 404、解析の失敗は 500 にそろえる |
| 単一の project で起動したとき | 書く口と、登録簿が要る口は 501 |

これらの不ぞろいは、新しい操作 ([common.md](./common.md)) で一つの形にする。今の口の形は、相手が移るまで変えない。

## 静的 / 解析系 read

| メソッド | パス | 返り |
|---|---|---|
| GET | `/api/health` | 死活応答 `{ ok: true, service: "anatomia", version }`（`version` は `EXCUBITOR_SERVICE_VERSION`、空なら `"unknown"`）。認証・利用記録・アイドル計測の対象外（AIFormat RULE_SRE §2） |
| GET | `/api/graph` | `{ nodes, edges }`。関数グラフの全体（`?project=<id>`） |
| GET | `/api/metrics` | `NodeMetrics[]`（`?project=<id>`） |
| GET | `/api/domains` | `{ domains: string[], cards: [] }`（`?project=<id>`） |
| GET | `/` | 管理パネル SPA（index.html） |
| GET | `/domain-view-logic.js`、`/web-views-logic.js`、`/deeplink-logic.js`、`/source-view-logic.js`、`/source-view-panel.js` | 管理パネルの部品 |

## プロジェクト管理（manager モードのみ）

| メソッド | パス | 内容 |
|---|---|---|
| GET | `/api/projects` | list + selected |
| POST | `/api/projects` | add + analyze（body `{ name, rootPath, knowledgeWriteRoot? }`）。解析が終わってから 201 `{ project, analyzed: { files, functions } }`。`rootPath` が在るかは確かめない |
| DELETE | `/api/projects/:id` | remove |
| POST | `/api/projects/:id/analyze` | (再)解析を順番待ちに入れ、202 `{ jobId, projectId, state }` |
| GET | `/api/analyze-jobs` | `{ jobs, active }`。`state` は `queued` / `running` / `done` / `failed`。常駐のメモリにだけあり、再起動で消える。`POST /api/projects` の解析は出ない |

新しい口では、登録と解析を分ける。登録は単発の `project.register` とし、`rootPath` が読めるフォルダでなければ何も登録せずに
`ANATOMIA_INVALID_ARGUMENT` を返す。解析は [`project.analysis.run`](./analysis.md#projectanalysisrun) で行う。

## per-project データ

| メソッド | パス | 内容 |
|---|---|---|
| GET | `/api/projects/:id/summary` | counts |
| GET | `/api/projects/:id/hotspots` | coupling/complexity 上位 N |
| GET | `/api/projects/:id/spec-links` | コード↔spec リンク |
| GET | `/api/projects/:id/domains` | ドメイン検出結果 |
| GET | `/api/projects/:id/vis-data` | vis-network データ（export.ts と共有） |
| GET | `/api/projects/:id/branch-diff` | ブランチ差分の関数 delta（`?base=<ref>`、→ feature/branch-diff.md） |
| GET | `/api/projects/:id/branches` | base セレクタ用の ref 一覧 `{ current, autoBase, candidates[] }` |
| GET | `/api/projects/:id/domain-view` | ドメイン別フォーカス + spec 由来の日本語説明（→ feature/domain-view.md） |
| POST | `/api/projects/:id/test-suggestions` | Augur の通常提案。`focusedTesting.domains` 指定時は Anatomia 解析に基づく集中的テスト提案（→ feature/focused-testing.md）。Augur は CLI 子プロセスで呼ぶ（→ interface/augur-bridge.md） |
| GET | `/api/projects/:id/access-patterns` | singleton/Service Locator/Facade のヒューリスティック検出 + アクセス元ドメイン（→ feature/access-patterns.md） |
| GET | `/api/projects/:id/screens` | 静的画面構成 ScreenGraph（→ feature/screen-composition.md） |
| GET | `/api/projects/:id/scenes` | `{ manifest, scenes, observations, stale, staleReasons }` と、互換の `derived` / `manual` / `merged`。保存済みの SceneManifest を読むだけで、解析しない。無ければ `manifest: null`、`stale: true`（→ feature/scene-derivation.md）。単一の project で起動したときだけ、その場で導く |
| POST | `/api/projects/:id/scenes/sync` | `{ confirmSync: true, expectedHead }` → SceneManifest を導いて保存する。終わるまで答えない。`expectedHead` を省くか、先頭が違えば 409。文書の書き出しだけ失敗したときは 200 で `projectionsStale: true` |
| GET | `/scene-knowledge/:id` | シーンの正本を見る画面（HTML） |
| GET | `/api/projects/:id/review` | 決定的な構造レビュー（`?topHotspots=&maxList=`、→ feature/code-review.md） |
| GET | `/api/projects/:id/modules` | 機能の区分けと凝集の評価 |
| GET | `/api/projects/:id/spec-links/candidates` | `{ project, threshold, candidates }` — 確定してよい結び付きの候補 |
| POST | `/api/projects/:id/spec-links/ratify` | `{ from, to }` → 結び付きを確定して宣言に書く（→ feature/spec-linkage.md） |
| POST | `/api/projects/:id/refactoring-tasks` | `{ confirm: true, proposalId }` → 直す案を外の作業管理に登録する。束が無いか、案が有効でなければ 409、外の失敗は理由によらず 503 |
| GET | `/api/projects/:id/spec-config` | spec 正本の解決結果 `{ source: configured\|auto\|root\|missing, dirs? }`（→ feature/spec-source-config.md） |
| PUT | `/api/projects/:id/spec-config` | `{ specDirs: string[] }` で設定 / `{ specDirs: null }` でクリア（自動検出に戻す）。mutation なので ANATOMIA_WEB_TOKEN ゲート対象 |

## 準備済みの束（Web cache）

`prepare-web-cache` が作った束だけを読み、解析しない。束が無ければ 409 `{ error: "not-prepared", view }`。

| メソッド | パス | 内容 |
|---|---|---|
| POST | `/api/projects/:id/prepare-web-cache` | 束を作る仕事を順番待ちに入れ、202。SceneManifest が無いと、仕事が後から失敗する |
| GET | `/api/prepare-jobs` | `{ jobs, active }`。`/api/analyze-jobs` と同じ形で、`phase` が付く。二つの順番待ちは別々に動く |
| GET | `/api/projects/:id/web/manifest` | `{ prepared: false }` か `{ prepared: true, preparedAt, fingerprint, views, counts, stale }` |
| GET | `/api/projects/:id/web/:view` | `{ view, preparedAt, fingerprint, data }`。`view` は 13 種。知らない名前は 404 |
| GET | `/api/projects/:id/web/graph-slice/:mode/:key` | 一つの群のグラフ。`mode` は `function` / `class` |
| POST | `/api/projects/:id/web/search` | `{ query }` → `{ query, intent, results }`。LLM を二回待つ。LLM が無ければ 501 |
| GET | `/api/projects/:id/scene-view` | シーンの束の中身だけ |
| GET | `/api/projects/:id/entrypoint-graph` | 入口の束の中身だけ |
| GET | `/api/projects/:id/entrypoint-graph/:entryId` | `{ entry, nodes, edges, diagnostics }`。一つの入口から届く範囲 |
| GET | `/api/projects/:id/business-domain-view`、`/api/projects/:id/program-domain-view` | 業務とプログラムのドメインの束の中身だけ |
| GET | `/api/projects/:id/map/domains` | 準備済みのドメインの一覧 |
| GET | `/api/projects/:id/map/functions/:domainId` | 一つのドメインの関数（`?limit=&offset=&layer=business\|program&name=`） |
| GET | `/api/projects/:id/map/function/:anchor` | 一つの関数の持ち主のドメイン |

## ドメインの索引（project をまたぐ）

| メソッド | パス | 内容 |
|---|---|---|
| GET | `/api/domain-map/search` | `?q=&limit=`（4096 文字、50 件まで）→ `{ query, projects, count, hits, notes }`。変わった project の宣言だけを読み直す。解析しない |
| GET | `/api/domain-map/:project` | 一つの project の索引 |

## domain organization と knowledge

正本は [feature/domain-organization.md](../feature/domain-organization.md) と
[data/domain-knowledge-log.md](../data/domain-knowledge-log.md)。失敗は `{ error: 文 }` で、衝突と読める文なら 409、ほかは 400
（project が無いときも 400）になる。

| メソッド | パス | 内容 |
|---|---|---|
| GET | `/domain-organization/:id` | 編成の画面（HTML） |
| GET | `/api/projects/:id/domain-organization` | ドメイン、関数の持ち主、仕様の結び付きの全体。解析を待つ |
| GET | `/api/projects/:id/knowledge/status` | `{ projectId, knowledgeHead, sourceRevision, rebuildRequired, sceneProjection, staleReasons }` |
| POST | `/api/projects/:id/knowledge/migration/plan` | 古い形からの移行の案。書かない |
| POST | `/api/projects/:id/knowledge/migration/apply` | `{ confirmApply, expectedSourceFingerprint, expectedHead }` → 移行を書く |
| POST | `/api/projects/:id/domain-organization/proposals/spec` | 仕様から案を作る。解析を待つ。LLM は使わない |
| POST | `/api/projects/:id/domain-organization/proposals/assignment` | `{ anchorId, domainId }` → 関数を移す案。解析を待つ |
| POST | `/api/projects/:id/domain-organization/proposals/reconciliation` | `{ inputs }` → ずれの分類と案。解析しない |
| POST | `/api/projects/:id/domain-organization/proposals/review-notes` | `{ notes }` → 指摘の文から案。受けられない指摘は `rejected` に理由を入れる。解析しない |
| POST | `/api/projects/:id/domain-organization/gate-a` | 承認したドメインの意味と階層を保存する。解析しない |
| POST | `/api/projects/:id/domain-organization/gate-b` | 承認した関数の割り当てを保存し、解析し直して残りを数える |
| POST | `/api/projects/:id/domain-organization/gate-c` | 承認した分割、統合、境界の変更を保存し、解析し直して残りを数える |
| GET | `/api/projects/:id/adjust/model` | 古い調整の画面が読む分類とシーン |
| POST | `/api/projects/:id/adjust/domain`、`…/adjust/module`、`…/adjust/scene`、`…/adjust/domain-organization`、`…/adjust/retune` | 廃止ずみ。5 つとも必ず 410。管理パネルには、まだ呼ぶボタンが残っている |

## 人間承認付きドメイン発見

正本は [feature/domain-discovery-workflow.md](../feature/domain-discovery-workflow.md)。
proposal / inspect は read-only、apply は人間確認と解析 snapshot の一致が必須。

| メソッド | パス | 内容 |
|---|---|---|
| POST | `/api/projects/:id/flow/draft` | 解析済み spec または `discordMessageUrl` 添付→ドメイン候補 + reconcile preview（保存しない） |
| POST | `/api/projects/:id/flow/apply` | Gate A。編集済み候補を `confirmApply` + `snapshotId` で適用し孤立調査へ進む |
| GET | `/api/projects/:id/flow/orphans` | 未所属関数の全 `file:line`、module group、大群候補、閾値未満残余 |
| POST | `/api/projects/:id/flow/orphan-proposals` | 選択した大群を LLM で詳細調査し、domain + feature spec draft を返す（保存しない） |
| POST | `/api/projects/:id/flow/orphan-apply` | Gate B。人間補足済み候補だけを保存し、再解析した残余未所属一覧を返す |
| GET | `/api/projects/:id/flow/drafts` | 現在保存されている editable domain definitions |
| GET | `/api/flow/drafts` | `?dir=` のフォルダにある定義 |
| POST | `/api/flow/draft` | `discordMessageUrl`（または `repoPath` / `specPath`）から proposal。Discord/global 時は `dir` 必須 |

`minGroupFunctions` は正の整数（既定 3）。`snapshotId` が現在解析と異なる場合は
`409 stale_*`。Gate A / B で `confirmApply:true` が無ければ `409 human_confirmation_required`。
生成 spec は既存 `spec/feature/domain-<slug>.md` を暗黙に上書きしない。
Gate A の承認 marker が無い、または承認後に ontology が変わった状態で step 3 以降を呼ぶと
`409 gate_a_required|gate_a_stale`。ファイル適用後の registry 同期・再解析だけが失敗した場合は、
適用済み path と再解析要求を含む `202` を返し、適用そのものを失敗扱いに偽装しない。
Discord 添付 mode は `ANATOMIA_DISCORD_BOT_TOKEN` が無ければ `501`。複数の Markdown/text 添付は
`attachmentId` / `attachmentName` で一意選択し、曖昧なら `409`（→ feature/domain-authoring.md）。

## warm harness（per-edit / per-prompt フック）

常駐ゆえ解析済みプロジェクトを warm 保持し sub-second で応答する。フックは server 不在なら
無言で skip する薄い HTTP クライアント。

| メソッド | パス | 内容 |
|---|---|---|
| POST | `/api/verify` | `{ diff, project? }` → `Verdict`（5 ゲート） |
| GET | `/api/context` | `?project=&task=` → `ContextBundle` |
| POST | `/api/integral` | `{ project?, entry: { ref, scope }, graph?, range?, judge? }` → `IntegralReport`（→ feature/integral-search.md）。`judge: true` なら LLM を待つ |
| POST | `/api/plan` | `{ project, projects?, task, llm?, okf? }` → `{ plan, markdown, okf? }`（→ feature/domain-plan.md）。`llm` の既定は true（LLM 分解、10 秒級）。`false` で決定的分解のみ。manager モード専用（単一 context では 501） |

## キャッシュ / コスト / トレース

| メソッド | パス | 内容 |
|---|---|---|
| GET | `/api/cache-stats` | `{ enabled, logPath?, report?, cost?, session? }`（A-3 cache hit 率。`?session=<id>` で一つの作業に絞る） |
| GET | `/api/analysis-cache` | 解析の使い回しの置き場所と、当たりの数 |
| GET | `/api/request-usage` | `?from=&to=`（UTC の日付、31 日まで）→ 口ごとの呼び出しの数と時間 |
| POST | `/api/cost-feed` | 他サービスからの cost 要約を取り込み（→ data/cost-feed.md） |
| GET | `/api/cost-feed` | 集計 cost レポート（パネル用） |
| GET | `/api/trace/timeline` | `TimelineData`（動的 viz、→ feature/dynamic-trace-and-phase.md） |
| GET | `/api/trace/active` | `ActiveOverlay` |
| GET | `/api/trace/where` | `WhereLabel` |

## ドメインのコードを見る（Tela / Web）

ドメイン一覧の各カードの「コードを見る (Tela / Web)」から、そのドメインの実装関数を選んで
Tela のソース専用ウインドウで開くか、ブラウザ上で表示する。カードの中で完結するので、
元のドメインへはそのまま戻れる。候補は解析結果の implementor から作り、全件を選択肢にする
（先頭ファイルを推測で開かない）。

| メソッド | パス | 内容 |
|---|---|---|
| GET | `/api/projects/:id/source-view/candidates?domain=` | `{ ok, domain, candidates: [{ anchor, name, enclosingType, file, line }] }`（file は repo 相対、位置順） |
| GET | `/api/projects/:id/source-view/status` | `{ configured, local, message? }` — 起動できない理由を先に出す |
| GET | `/api/projects/:id/source-view/content?file=&line=` | Web 表示。`{ ok, file, line, lineCount, stale, start, lines[], enclosing }` |
| POST | `/api/projects/:id/source-view/launch` | `{ file, line, acceptStale? }` → `{ ok: true, file, line, stale }` または `{ ok: false, reason, message, file, line }` |

### Tela source viewer launch

- content / launch は `AnalysisContext.files` に含まれるファイルだけを許可し、対象外は 422 `not-analyzed`（日本語 message、file / line 付き）で拒否する。内容ハッシュ未記録の解析済みファイルも許可する。
- Tela 起動は Host が必須で、ポートを除いたホストが loopback の場合だけ local とする（`[::1]` 対応）。Host 欠落・外部名は `cross-origin` で拒否する。

- **どの端末のファイルをどこで開くか**: Anatomia web サーバが動く PC 上で、その PC のファイルを
  Tela（`tela_source --font <ttf> --source <file> --line <N>`）で開く。ソケットが loopback で、
  かつ転送ヘッダ（`Forwarded` / `X-Forwarded-*` / `X-Real-IP` / `CF-Connecting-IP`）が無い直接の
  要求だけを起動対象にする。別端末・中継（Excubitor viewer、トンネル）からの要求は 403
  `remote-client` / `forwarded` で断り、ファイルと行を返す。`Origin` がサーバ自身でない要求は
  `cross-origin` で断る。
- **何を起動するか**: ビューアとフォントはサーバの設定 `ANATOMIA_TELA_SOURCE_BIN` /
  `ANATOMIA_TELA_FONT`（任意で `ANATOMIA_TELA_FONT_SIZE` 8..48）だけから取る。未設定・ファイルが
  無い場合は推測せず 503 `not-configured` / `viewer-missing` / `font-missing`。要求からコマンドや
  実行パスを組み立てない。起動は引数配列・`shell: false`・detached。
- **どのマシンで出すか**: 「Tela で開く」は Tela がインストール済みのマシン（status の
  `configured: true` = ビューアとフォントが実在）でだけ表示する。未インストールのマシンでは
  ボタンも設定を促す案内も出さず、Web 表示だけを出す（neco 2026-10-13「Telaはインストール済みの
  マシンのみ有効」）。インストール済みでも別端末・中継から開いている場合は、ボタンを残して
  開けない理由を添える。判定は `viewerChoices`（source-view-logic.js）。
- **パスの検証**: 要求は repo 相対パスと行のみ。登録プロジェクトの root 配下に解決し、symlink を
  辿った後も root 配下であることを確かめる。絶対パス・`..` 越え・NUL は拒否。8 MiB 超は
  `too-large`。行は Tela と同じ規則（CRLF / LF / 単独 CR、空ファイルは 1 行）で数え、範囲外は
  `line-out-of-range`。
- **解析後の変更**: ファイルの SHA-256 が解析時の `contentHash` と異なる場合は 409 `stale`。
  利用者は「現在の内容で開く」（`acceptStale: true`）か再解析を選ぶ。存在しないファイルは
  `missing-file`（再解析を案内）、範囲外の行は「先頭から開く」を選べる。
- 実装: `src/adapters/web/source-view-{target,launch,request,candidates}.ts`、
  `src/adapters/web/routes/source-view.ts`、画面ロジック `src/adapters/web/public/source-view-logic.js`、
  画面（ドメインカードの候補選択・起動結果・Web 表示）`src/adapters/web/public/source-view-panel.js`（index.html はカードにボタンを置くだけ）。
  Tela の描画・閲覧状態は Tela が持ち、Anatomia は複製しない。

### Web source view

neco 2026-10-13「Web で指定のコードをビジュアライズする実装も欲しい」。Tela はサーバ PC に
開くため、どこから開いていても読めるブラウザ表示を併設する。

- 同じパス検証（上記）を通したファイルの、指定行の前 40 行・後 80 行を返す。「前へ / 次へ」で
  窓を移動する。行番号は元ファイルのまま。
- 指定行を含む解析済み関数（最内）の範囲を強調し、その関数の呼び出し元・呼び出し先
  （calls 辺、各 30 件まで、超えたら `truncated`）を表示する。名前を押すとその関数へ移る。
- 本文は文字列として返し、画面は `textContent` で描く（HTML として解釈しない）。UTF-8 として
  読めないファイルは `not-utf8` で断る。読み取り専用で、転送経由の閲覧も許可する（起動を
  伴わないため。サーバ自体の公開範囲は loopback 既定 / `ANATOMIA_WEB_TOKEN` に従う）。

## ルート台帳

Node 22 のサーバーへ実際に送った要求と応答を [routes.json](../../native/tests/golden/web/routes.json) に実行順で記録する。単独の登録89件とループで登録する静的 JavaScript 5件を区別し、全94件を照合する。状態欄はこの入力で観測した値であり、各ルートが返し得る状態を列挙したものではない。

テスト用の登録プロジェクトで解析と画面の準備を完了させ、変更要求にテスト用の Bearer 値を付ける。認証なしの確認、空の索引とデータを持つ索引、承認を伴わない要求、Tela 未設定時の応答も収録する。旧 adjust の直接書き込みは 410。HTML と JavaScript は内容種別、バイト数、SHA-256 を記録する。

`node scripts/native/entry-inventory.mjs --write` でこの表と環境変数表を更新する。照合には `--check` を使う。

<!-- begin scripts/native/entry-inventory.mjs -->
| メソッド | パス | 実測した HTTP 状態 | 定義元（src/adapters/web/） |
|---|---|---|---|
| DELETE | `/api/projects/:id` | 200 | `routes/projects.ts` |
| GET | `/` | 200 | `server.ts` |
| GET | `/api/analysis-cache` | 200 | `routes/cache.ts` |
| GET | `/api/analyze-jobs` | 200 | `routes/projects.ts` |
| GET | `/api/cache-stats` | 200 | `routes/cache.ts` |
| GET | `/api/context` | 200 | `routes/harness.ts` |
| GET | `/api/cost-feed` | 200 | `routes/cost.ts` |
| GET | `/api/domain-map/:project` | 200 | `routes/domain-map.ts` |
| GET | `/api/domain-map/search` | 200 | `routes/domain-map.ts` |
| GET | `/api/domains` | 200 | `server.ts` |
| GET | `/api/flow/drafts` | 200 | `routes/flow.ts` |
| GET | `/api/graph` | 200 | `server.ts` |
| GET | `/api/health` | 200 | `routes/health.ts` |
| GET | `/api/metrics` | 200 | `server.ts` |
| GET | `/api/prepare-jobs` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects` | 200 | `routes/projects.ts` |
| GET | `/api/projects/:id/access-patterns` | 200 | `routes/patterns.ts` |
| GET | `/api/projects/:id/adjust/model` | 200 | `routes/adjust.ts` |
| GET | `/api/projects/:id/branch-diff` | 200 | `routes/branch.ts` |
| GET | `/api/projects/:id/branches` | 200 | `routes/branch.ts` |
| GET | `/api/projects/:id/business-domain-view` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/domain-organization` | 200 | `routes/domain-organization.ts` |
| GET | `/api/projects/:id/domain-view` | 200 | `routes/domain-view.ts` |
| GET | `/api/projects/:id/domains` | 200 | `routes/analysis.ts` |
| GET | `/api/projects/:id/entrypoint-graph` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/entrypoint-graph/:entryId` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/flow/drafts` | 200 | `routes/flow.ts` |
| GET | `/api/projects/:id/flow/orphans` | 409 | `routes/flow.ts` |
| GET | `/api/projects/:id/hotspots` | 200 | `routes/analysis.ts` |
| GET | `/api/projects/:id/knowledge/status` | 200 | `routes/domain-organization.ts` |
| GET | `/api/projects/:id/map/domains` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/map/function/:anchor` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/map/functions/:domainId` | 200, 404 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/modules` | 200 | `routes/integral.ts` |
| GET | `/api/projects/:id/program-domain-view` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/review` | 200 | `routes/analysis.ts` |
| GET | `/api/projects/:id/scene-view` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/scenes` | 200 | `routes/screens.ts` |
| GET | `/api/projects/:id/screens` | 200 | `routes/screens.ts` |
| GET | `/api/projects/:id/source-view/candidates` | 200 | `routes/source-view.ts` |
| GET | `/api/projects/:id/source-view/content` | 200 | `routes/source-view.ts` |
| GET | `/api/projects/:id/source-view/status` | 200 | `routes/source-view.ts` |
| GET | `/api/projects/:id/spec-config` | 200 | `routes/projects.ts` |
| GET | `/api/projects/:id/spec-links` | 200 | `routes/analysis.ts` |
| GET | `/api/projects/:id/spec-links/candidates` | 200 | `routes/spec-links.ts` |
| GET | `/api/projects/:id/summary` | 200 | `routes/analysis.ts` |
| GET | `/api/projects/:id/vis-data` | 200 | `routes/analysis.ts` |
| GET | `/api/projects/:id/web/:view` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/web/graph-slice/:mode/:key` | 200 | `routes/web-cache.ts` |
| GET | `/api/projects/:id/web/manifest` | 200 | `routes/web-cache.ts` |
| GET | `/api/request-usage` | 200 | `request-usage.ts` |
| GET | `/api/trace/active` | 200 | `server.ts` |
| GET | `/api/trace/timeline` | 200 | `server.ts` |
| GET | `/api/trace/where` | 200 | `server.ts` |
| GET | `/deeplink-logic.js` | 200 | `server.ts` |
| GET | `/domain-organization/:id` | 200 | `routes/domain-organization.ts` |
| GET | `/domain-view-logic.js` | 200 | `server.ts` |
| GET | `/scene-knowledge/:id` | 200 | `routes/screens.ts` |
| GET | `/source-view-logic.js` | 200 | `server.ts` |
| GET | `/source-view-panel.js` | 200 | `server.ts` |
| GET | `/web-views-logic.js` | 200 | `server.ts` |
| POST | `/api/cost-feed` | 200 | `routes/cost.ts` |
| POST | `/api/flow/draft` | 200 | `routes/flow.ts` |
| POST | `/api/integral` | 200 | `routes/integral.ts` |
| POST | `/api/plan` | 200 | `routes/plan.ts` |
| POST | `/api/projects` | 201 | `routes/projects.ts` |
| POST | `/api/projects/:id/adjust/domain` | 410 | `routes/adjust.ts` |
| POST | `/api/projects/:id/adjust/domain-organization` | 410 | `routes/adjust.ts` |
| POST | `/api/projects/:id/adjust/module` | 410 | `routes/adjust.ts` |
| POST | `/api/projects/:id/adjust/retune` | 410 | `routes/adjust.ts` |
| POST | `/api/projects/:id/adjust/scene` | 410 | `routes/adjust.ts` |
| POST | `/api/projects/:id/analyze` | 202 | `routes/projects.ts` |
| POST | `/api/projects/:id/domain-organization/gate-a` | 400 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/domain-organization/gate-b` | 400 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/domain-organization/gate-c` | 400 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/domain-organization/proposals/assignment` | 200 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/domain-organization/proposals/reconciliation` | 200 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/domain-organization/proposals/review-notes` | 400 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/domain-organization/proposals/spec` | 200 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/flow/apply` | 409 | `routes/flow.ts` |
| POST | `/api/projects/:id/flow/draft` | 200 | `routes/flow.ts` |
| POST | `/api/projects/:id/flow/orphan-apply` | 409 | `routes/flow.ts` |
| POST | `/api/projects/:id/flow/orphan-proposals` | 409 | `routes/flow.ts` |
| POST | `/api/projects/:id/knowledge/migration/apply` | 400 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/knowledge/migration/plan` | 200 | `routes/domain-organization.ts` |
| POST | `/api/projects/:id/prepare-web-cache` | 202 | `routes/web-cache.ts` |
| POST | `/api/projects/:id/refactoring-tasks` | 409 | `routes/refactoring-tasks.ts` |
| POST | `/api/projects/:id/scenes/sync` | 200 | `routes/screens.ts` |
| POST | `/api/projects/:id/source-view/launch` | 503 | `routes/source-view.ts` |
| POST | `/api/projects/:id/spec-links/ratify` | 400 | `routes/spec-links.ts` |
| POST | `/api/projects/:id/test-suggestions` | 400 | `routes/test-suggestions.ts` |
| POST | `/api/projects/:id/web/search` | 200 | `routes/web-cache.ts` |
| POST | `/api/verify` | 200, 401 | `routes/harness.ts` |
| PUT | `/api/projects/:id/spec-config` | 200 | `routes/projects.ts` |
<!-- end scripts/native/entry-inventory.mjs -->

## 関連

- 機能: [feature/graph-export-and-panel.md](../feature/graph-export-and-panel.md)
- データ: [data/project-cache.md](../data/project-cache.md)、[data/cost-feed.md](../data/cost-feed.md)
