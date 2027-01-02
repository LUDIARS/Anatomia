---
title: 解析と、解析結果を読む API
type: interface
service: anatomia
domain: static-anatomy
status: planned
---

# 解析と、解析結果を読む API

project の解析、表示用の束の準備、解析結果の読み取りをまとめる。共通の決まりと、単位 `analysis` は
[common.md](./common.md) が正本である。操作の番号は[一覧](./README.md#サービス間の操作-22)にあり、版はすべて 1 とする。

| 名前 | 使うとき |
|---|---|
| [`project.analysis.run`](#projectanalysisrun) | 今の内容で解析し、次に読む人を待たせない |
| [`project.view.prepare`](#projectviewprepare) | 画面が読む 13 の束を作り直す |
| [`project.view.read`](#projectviewread) | 解析から作る一覧を一つ読む |
| [`domain.map.read`](#domainmapread) | ドメインの一覧と、実装があるかを読む |
| [`code.graph.select`](#codegraphselect) | ドメインや関数を選び、その周りのグラフだけを読む |
| [`code.symbol.search`](#codesymbolsearch) | 語に当たる関数や型を探す |

## project.analysis.run

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 呼び出し元が、今の内容の解析を済ませ、結果の版を受け取る |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。書く操作 |
| 副作用 | 解析の使い回しの記録と、入口の一覧を更新する。どちらも作り直せる |
| 使う相手 | `revisor`、`concordia`、`browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600 と `entrypoints` 60、`snapshot` 30 の合計 690 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `true`。再起動したら、書き終えていない単位を最初からやり直す。結果は同じになる |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 4 (解析は一つを分け合う)。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `force` | 真偽 | 任意 | 既定は `false`。`true` なら、同じ指紋の結果があっても解析し直す |

### チェーンの形

```text
project-analysis
├─ analysis                           内容を解析する
├─ entrypoints   after analysis       入口の一覧を合わせる
└─ snapshot      after analysis       件数の控えを書く
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | [共通の単位](./common.md#共通の単位-analysis) | 同左 | 自分 | 上限 600 秒 |
| `entrypoints` | `analysis` | 任意 | `status:Name, entries:整数` | `entrypoint-sync-failed` (再試行可) | 自分 | 1 秒、上限 60 秒 |
| `snapshot` | `analysis` | 任意 | `domains:整数, links:整数, warnings:整数` | `write-failed` (再試行可) | 自分 | 0.1 秒、上限 30 秒 |

深さは 2、単位の数は 4 で決まっている。解析結果は途中でも使ってよい。

### 応答とエラー

`data` は `sourceRevision:Revision, cacheHit:真偽, files:整数, functions:整数, warnings:整数`。拒否は共通の拒否だけである。

### 状態と受け入れケース

固有の状態は無い。チェーンの仕様に従う。

| 入力・状況 | 期待結果 |
|---|---|
| 内容が変わっていない | 1 秒以内に `succeeded`、`cacheHit` が真 |
| 初めての解析で 170 秒かかる | 1 秒で `pending`、`analysis` が終わった所で push、最後の push で `succeeded` |
| 二つのサービスが同じ版の解析を同時に求める | 解析は一度だけ走り、両方に同じ `sourceRevision` が届く |
| 入口の一覧だけ失敗する | 根は `succeeded`。`entrypoints` だけが `failed` |
| 登録した場所が消えている | `analysis` が `source-unreadable`、根は `failed`。0 件の成功にはしない |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/projects/:id/analyze` は 202 を返し、`GET /api/analyze-jobs` を繰り返し読む。`POST /api/projects` は登録と解析を一度に行い、終わるまで答えない |
| 今の相手 | 管理パネル。Revisor は CLI の `project add` と `project analyze` |
| 変わること | 問い合わせの繰り返しが要らない。再起動しても仕事が消えない。登録は [`project.register`](./web.md#プロジェクト管理manager-モードのみ) に分ける |
| 並べて動かす間 | 管理パネルと Revisor が移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## project.view.prepare

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面と Concordia が、解析を待たずに読める束を作っておく |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。書く操作 |
| 副作用 | 表示用の束を置き換える。作り直せる |
| 使う相手 | `concordia`、`browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 1200000。`analysis` 600、`scenes` 90、`views` 180、`publish` 30 の合計 900 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`publish` を始めた後は、最後まで進める |
| 同時に進める数 | project ごとに 1、全体で 2。project の上限を超えたら `CHAIN_BUSY` |

### 要求

`project:Project` (必須) だけである。

### チェーンの形

```text
project-view-prepare
├─ analysis
├─ scenes     after analysis     シーンの正本を読む。古いか無ければ、導いたものを使う
├─ views      after scenes       束を作る
│  └─ view × 13 (並列)
└─ publish    after views        全部を一度に差し替える
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `scenes` | `analysis` | 任意 | `basis:"canonical"\|"derived", scenes:整数` | `derive-conflict` (再試行不可)。失敗したら、シーンの無い束を作る | 自分 | 1 秒、上限 90 秒 |
| `views` | `scenes` | 必須 | `built:整数` | 子の失敗は `child-failed` | 自分 | 2〜60 秒、上限 180 秒 |
| `view`。`key` は束の名前 | - | 必須 | `items:整数, bytes:整数` | `view-failed` (再試行可) | 自分 | 上限 120 秒 |
| `publish` | `views` | 必須 | `preparedAt:Time` | `write-failed` (再試行可。前の束が残る) | 自分 | 0.5 秒、上限 30 秒 |

- 深さは 3、単位の数は 18 で決まっている。
- 束の名前は `graph`、`domain-view`、`business-domain-view`、`program-domain-view`、`scene-view`、`entrypoint-view`、
  `access-patterns`、`hotspots`、`spec-links`、`domains`、`scene-modules`、`search-corpus`、`domain-map`。
- 差し替えは一度に行うので、新しい束と古い束が混ざって読まれることは無い。

### 応答とエラー

`data` は `sourceRevision:Revision, preparedAt:Time, views:整数`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる小さな project | 2 秒ほどで終わるので、`pending` の後に push で `succeeded` |
| 内容も束も変わっていない | 1 秒以内に `succeeded`。`preparedAt` は前の時刻のまま |
| 一つの束が失敗する | 根は `failed`。`publish` は `skipped` で、前の束がそのまま読める |
| シーンの正本が無い | 導いたシーンで作り、根は `succeeded`。サーバの道筋を含む文は返さない |
| 準備の途中で再起動する | 再起動の後にやり直して終わる |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/projects/:id/prepare-web-cache` は 202 を返し、`GET /api/prepare-jobs` を繰り返し読む。シーンの正本が無いと、後から失敗し、絶対の道筋を含む文が入る |
| 今の相手 | 管理パネル |
| 変わること | 正本が無くても作れる。どの束で失敗したかが分かる |
| 並べて動かす間 | 管理パネルが移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## project.view.read

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、解析から作る一覧を一つ、今の内容で読む |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作))、`concordia` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600 と `build` 120、`page` 10 の合計 730 秒に、順番待ちを足した |
| `retainMs` | 600000。やり直しが安いので短くする |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 8。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `view` | Name | 必須 | 下の表の名前 |
| `source` | `"current"` \| `"prepared"` | 任意 | 既定は `current`。`prepared` は `project.view.prepare` の束を読み、解析しない |
| `domain`、`base` | 文字列 | 任意 | `view` ごとの絞り込み (下の表)。256 文字まで |
| `limit` | 整数 | 任意 | 1〜500。既定は 100 |
| `after` | 文字列 | 任意 | 前の結果の `next` |

| `view` | 今の HTTP の口 | 並び |
|---|---|---|
| `hotspots` | `GET /api/projects/:id/hotspots`、`/api/metrics` | 点の高い順 |
| `spec-links` | `…/spec-links` | 節の ID |
| `spec-link-candidates` | `…/spec-links/candidates` | 点の高い順 |
| `domains` | `…/domains`、`/api/domains` | 名前 |
| `review` | `…/review` | 種類、位置 |
| `domain-view` | `…/domain-view` | 名前。`domain` で一つに絞る |
| `modules` | `…/modules` | 名前 |
| `access-patterns` | `…/access-patterns` | 位置 |
| `screens` | `…/screens` | 位置 |
| `branch-diff` | `…/branch-diff` | 位置。`base` は比べる ref |
| `source-candidates` | `…/source-view/candidates` | 位置。`domain` が必須 |
| `orphans` | `…/flow/orphans` | 群の大きい順 |
| `business-domain-view`、`program-domain-view`、`scene-view`、`entrypoint-view` | 同じ名前の口 | 名前。`source` は `prepared` だけ |

全体のグラフは返さない。画面の `vis-data` に当たるものは、`source: "prepared"` の束を、群ごとに読む今の口
(`…/web/graph-slice/:mode/:key`) を使い続ける。

### チェーンの形

```text
project-view-read
├─ analysis                      (source が current のときだけ)
├─ build    after analysis       (同上) 一覧を作る。同じ版のものがあれば使う
└─ page     after build          求めた範囲を返す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `build` | `analysis` | 必須 | `total:整数, reused:真偽` | `base-not-found` (`branch-diff` の `base` が無い。再試行不可)、`view-failed` (再試行可) | 自分。`branch-diff` は git を呼ぶ | 0.1〜10 秒、上限 120 秒 |
| `page` | `build` | 必須 | `items:map[], next:文字列\|null` | `not-prepared` (`prepared` の束が無い。`project.view.prepare` を呼ぶ。再試行不可)、`cursor-invalid` (再試行不可) | 自分 | 0.1 秒、上限 10 秒 |

深さは 2、単位の数は最大 4 (`prepared` なら 2)。`items` の一件の形は、今の口の一件と同じとし、[web.md](./web.md) と、
それぞれの feature の文書が正本になる。位置は RepoPath で返す。

### 応答とエラー

`data` は `view:Name, sourceRevision:Revision, stale:真偽, total:整数, next:文字列|null`。`stale` は、`prepared` の束が今の内容より
古いときに真になる。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 内容が変わっていない `hotspots` | 1 秒以内に `succeeded` |
| ファイルを変えた直後の大きな project | `pending` の後、push で終わる。「project が無い」にはならない |
| `branch-diff` の `base` が無い | `build` が `base-not-found`、`page` は `skipped`、根は `failed`。`analysis` の結果は残る |
| 束が無い `scene-view` | `page` が `not-prepared` |
| 1 MiB を超える一覧 | `limit` より少ない件数と `next` を返す |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 上の表の GET。解析が終わるまで答えず、失敗を 404 の「project が無い」で返す |
| 今の相手 | 管理パネルは `screens`、`branch-diff`、`orphans`、`source-candidates` と、準備した束。Concordia の `src/domain-review/anatomia-client.ts` は `domains`、`business-domain-view`、`program-domain-view` (4 秒)。ほかの口を呼ぶ所は、公開のコードでは見つからない |
| 変わること | 待つ間も途中の状態が見える。解析の失敗と、登録が無いことを見分けられる。続きは `next` で読む |
| 並べて動かす間 | 相手ごとに移し、呼び出しが 14 日間無くなった口から、消す承認を求める |

## domain.map.read

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | Praeforma が、仕様のドメインと、コードのドメインを突き合わせる |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし |
| 使う相手 | `praeforma` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`declarations` 10、`analysis` 600、`domains` 60 の合計 670 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 4。超えたら `CHAIN_BUSY` |

### 要求

`project:Project` (必須)、`limit:整数` (1〜500、既定 200)、`after:EntityId` (任意)。

### チェーンの形

```text
domain-map
├─ declarations                        宣言と、承認済みの記録を読む
├─ analysis      after declarations
└─ domains       after analysis        実装の数を合わせて返す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `declarations` | - | 必須 | `knowledgeHead:文字列\|null, domains:{ id:EntityId, name:文字列, purpose:文字列 }[], next:EntityId\|null` | `source-unreadable`、`declaration-invalid`、`cursor-invalid` (再試行不可) | 自分 | 0.1 秒、上限 10 秒 |
| `analysis` | `declarations` | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `domains` | `analysis` | 必須 | `domains:{ id:EntityId, name:文字列, implementationStatus:"implemented"\|"missing", implementors:整数 }[], next:EntityId\|null` | なし | 自分 | 0.1 秒、上限 60 秒 |

深さは 2、単位の数は 4 で決まっている。`declarations` の結果は確定した宣言なので、実装の数を待たずに表示してよい。

- ドメインは、ドメイン知識の記録にある承認済みのもの (今の `…/domain-organization` の `domains`) で、ID の順に並べる。
  `declarations` と `domains` は同じ範囲 (`after` から `limit` 件) を返し、`next` も同じになる。
- 記録がまだ無い project では `knowledgeHead` が `null`、`domains` は空になる。失敗にはしない。
- `implementors` は、記録でそのドメインが持つコードの記号のうち、今の解析にも残っている数。`implementationStatus` は、
  記録に持ち物が一つでもあれば `implemented` (今の口と同じ)。持ち物があるのに `implementors` が 0 なら、記録が古い。
- `purpose` は 400 文字、`name` は 256 文字を超えた分を切る。

### 応答とエラー

`data` は `knowledgeHead:文字列|null, sourceRevision:Revision, total:整数, next:EntityId|null`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる | 1 秒以内に `succeeded` |
| 解析に 170 秒かかる | 1 秒で `pending`。ドメインの名前と目的は入っている。実装の数は push で届く |
| 解析に失敗する | 根は `failed`。`declarations` の結果は残る |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `GET /api/projects/:id/domain-organization` (0.8 MB になることがある) と `…/domain-view` |
| 今の相手 | Praeforma の `server/src/lib/anatomia-domains.ts`、`anatomia-domain-organization.ts`、`native/src/pf/anatomia/client.cpp` (15 秒で 502)、管理パネル |
| 変わること | 二つの口が一つになる。Praeforma が使う項目だけを返す |
| 並べて動かす間 | Praeforma と管理パネルが移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## code.graph.select

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | Praeforma が、選んだドメインか語に関わる処理だけを、図にする |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし |
| 使う相手 | `praeforma` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600 と `select` 30 の合計 630 秒に、順番待ちを足した |
| `retainMs` | 600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 8。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `domains` | 文字列の配列 | 任意 | 1〜32 件。ドメインの名前。大文字と小文字は区別しない |
| `symbols` | 文字列の配列 | 任意 | 1〜64 件。関数か型の anchor |
| `terms` | 文字列の配列 | 任意 | 1〜16 件、それぞれ 2〜64 文字。名前か道筋に含まれるものを選ぶ |
| `depth` | 整数 | 任意 | 0〜3。既定は 0。選んだものから辿る呼び出しの段数 |
| `limit` | 整数 | 任意 | 1〜1000。既定は 300 |

`domains`、`symbols`、`terms` の少なくとも一つが必要で、どれかに当たるものを選ぶ。

### チェーンの形

```text
code-graph-select
├─ analysis
└─ select    after analysis     選んだ範囲を返す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `select` | `analysis` | 必須 | `nodes:{ id:文字列, name:文字列, kind:Name, path:RepoPath, startLine:整数, domain:文字列\|null }[], edges:{ from:文字列, to:文字列, kind:Name }[], unknown:文字列[], truncated:真偽` | なし。見つからない名前は `unknown` に入れる | 自分 | 0.1 秒、上限 30 秒 |

深さは 2、単位の数は 3 で決まっている。`edges` は最大 4000 件で、両端が `nodes` にあるものだけを返す。名前、ID の順に並べ、同じ版では同じ結果になる。

- `kind` は、`nodes` では `function`、`method`、`class`、`module`、`file`、`edges` では `calls`、`depends`、`reads`、`writes`、
  `implements`、`overrides`、`includes` のどれか。
- `symbols` には、前の結果の `id` をそのまま渡す。
- `domain` は、その処理の持ち主のドメインの名前。持ち主が二つ以上あれば、定義の順で初めのものを入れる。
- `depth` は `calls` だけを、呼ぶ側から呼ばれる側へ辿る。先に選んだものを優先し、辿ったものは `limit` の残りに入れる。
- `nodes` を先に入れ、`edges` は[一つの結果の大きさ](./common.md#大きさ)に収まる所まで入れる。どちらかを切ったら `truncated` を真とする。
- `name` は 256 文字を超えた分を切る。

### 応答とエラー

`data` は `sourceRevision:Revision, nodes:整数, edges:整数, truncated:真偽`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる | 1 秒以内に `succeeded` |
| ファイルを変えた直後 | `pending` の後、push で終わる |
| 選んだドメインに関数が 900 ある | 300 件と `truncated` が真 |
| 知らないドメインだけを選ぶ | `succeeded`。`nodes` は空、`unknown` に名前が入る |
| 解析に失敗する | `select` は `skipped`、根は `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `GET /api/graph?project=`。全体を返す (関数 2,812 で 1.25 MB)。知らない project で 500 の本文だけの文を返す |
| 今の相手 | Praeforma の `server/src/lib/anatomia-graph/` と `native/src/pf/areas/a05_studio/graph.cpp` (全体を読んでから 300 件に絞る) |
| 変わること | 絞り込みが Anatomia の中に移る。Concordia は [`code.symbol.search`](#codesymbolsearch) へ移る |
| 並べて動かす間 | Praeforma と Concordia が移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## code.symbol.search

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | Concordia が、依頼の文に出てくる語がコードのどこにあるかを数える |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし |
| 使う相手 | `concordia` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600 と `search` 30 の合計 630 秒に、順番待ちを足した |
| `retainMs` | 600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 8。超えたら `CHAIN_BUSY` |

### 要求

`project:Project` (必須)、`terms:文字列[]` (必須。1〜16 件、それぞれ 1〜64 文字)、`limit:整数` (1〜100、既定 20)、
`allowStale:真偽` (既定 `false`。`true` なら、前の版の解析結果があればそれで答え、解析しない)。

### チェーンの形

```text
code-symbol-search
├─ analysis
└─ search    after analysis
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左。`allowStale` で前の結果が無ければ `not-analyzed` (再試行不可) | 自分 | 上限 600 秒 |
| `search` | `analysis` | 必須 | `counts:{ term:文字列, matches:整数 }[], hits:{ id:文字列, name:文字列, kind:Name, path:RepoPath, startLine:整数 }[]` | なし | 自分 | 0.1 秒、上限 30 秒 |

深さは 2、単位の数は 3 で決まっている。

- 語は、名前か道筋に含まれていれば当たりとする。大文字と小文字は区別しない。
- `hits` は、当たった語の多い順、名前、ID の順に並べる。`name` は 256 文字を超えた分を切る。
- `allowStale` で使う前の版は、今の常駐が解析して、まだ持っているものに限る。常駐を起動した直後は `not-analyzed` になる。
  内容を読めないときも、前の版で答えて `stale` を真とする。

### 応答とエラー

`data` は `sourceRevision:Revision, stale:真偽, nodes:整数, edges:整数, hits:整数` (`nodes` と `edges` は project 全体の数)。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる | 1 秒以内に `succeeded` |
| 内容が変わっていて、`allowStale` が真 | 前の版で 1 秒以内に `succeeded`、`stale` が真 |
| 内容が変わっていて、`allowStale` が偽 | `pending` の後、push で終わる |
| 一度も解析していない project で、`allowStale` が真 | `analysis` が `not-analyzed`、根は `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `GET /api/graph?project=` を読み、Concordia が名前と道筋を数える。CLI の `find`、MCP の `anatomia.find` は同じ探し方の別の口で、そのまま残す |
| 今の相手 | Concordia の `src/harness/prompt-research.ts` (350 ミリ秒で打ち切る) |
| 変わること | 全体のグラフを運ばない。呼ぶ側の待ちは `waitMs` 以上にする必要がある。待てない所は `allowStale` を使い、間に合わなければ結果を捨てる |
| 並べて動かす間 | `code.graph.select` と同じ |
