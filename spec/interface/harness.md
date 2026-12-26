---
title: 作業の前後に使う API
type: interface
service: anatomia
domain: delivery-surface
status: planned
---

# 作業の前後に使う API

作業の前に文脈と計画を渡し、作業の後に変更を確かめる操作をまとめる。共通の決まりと、単位 `analysis` は
[common.md](./common.md) が正本である。操作の番号は[一覧](./README.md#サービス間の操作-22)にあり、版はすべて 1 とする。

| 名前 | 使うとき | 今の口 |
|---|---|---|
| [`context.bundle.read`](#contextbundleread) | 作業に要るドメイン、規則、手本をもらう | `GET /api/context`、CLI `context`、MCP `anatomia.context` |
| [`task.plan.create`](#taskplancreate) | 作業をドメインごとの計画に分ける | `POST /api/plan`、CLI `plan` |
| [`change.verify`](#changeverify) | 差分を 5 つの関門で確かめる | `POST /api/verify`、CLI `verify`、MCP `anatomia.verify` |
| [`change.review.run`](#changereviewrun) | ブランチの差分を、一時の解析で調べる | CLI `pr-review` |
| [`integral.search`](#integralsearch) | 入口から、関わる処理と仕様を辿る | `POST /api/integral`、CLI `integral` |
| [`corpus.search`](#corpussearch) | 準備した索引を、文で探す | `POST /api/projects/:id/web/search` |

CLI と MCP の口はそのまま残す。チェーンを CLI で運ぶ形が決まったら、同じ単位で進み具合を出す。

## context.bundle.read

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 作業を始める側が、守る規則と手本を、作業の文に合わせてもらう |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし |
| 使う相手 | `concordia` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600 と `bundle` 30 の合計 630 秒に、順番待ちを足した |
| `retainMs` | 600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 8。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `task` | 文字列 | 必須 | 1〜16384 文字 |
| `session` | Id | 任意 | 記録に付ける、呼び出し元の作業の ID |
| `allowStale` | 真偽 | 任意 | 既定は `false`。`true` なら、前の版の解析結果があればそれで答える |

### チェーンの形

```text
context-bundle
├─ analysis
└─ bundle    after analysis
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左。`allowStale` で前の結果が無ければ `not-analyzed` (再試行不可) | 自分 | 上限 600 秒 |
| `bundle` | `analysis` | 必須 | `bundle:map, truncated:真偽`。形は [context supply](../feature/context-supply.md) の `ContextBundle` | なし | 自分 | 0.4 秒、上限 30 秒 |

深さは 2、単位の数は 3 で決まっている。`bundle` は 512 KiB までとし、超える分は優先度の低いものから落として `truncated` を
真にする。

### 応答とエラー

`data` は `sourceRevision:Revision, stale:真偽, domains:整数, rules:整数, exemplars:整数`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる | 1 秒以内に `succeeded` |
| ファイルを変えた直後 | `pending` の後、push で終わる |
| `allowStale` が真で、内容が変わっている | 前の版で 1 秒以内に `succeeded`、`stale` が真 |
| 解析に失敗する | `bundle` は `skipped`、根は `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `GET /api/context?project=&task=`。解析が終わるまで答えない。`task` を省くと `analyze` として扱う |
| 今の相手 | Concordia (30 秒、8 MiB まで)、作業の前の hook |
| 変わること | `task` が必須になる。待てない所は `allowStale` を使える |
| 並べて動かす間 | Concordia が移るまで残す。hook は HTTP のまま使うので、hook の移り先が決まるまで消さない |

## task.plan.create

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 委託する側が、作業の文を、触る project とドメインの計画に分ける |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。書く操作 (`save` が偽なら読む操作) |
| 副作用 | `save` が真のとき、対象のリポジトリの `.anatomia/plan/<指紋>.json` に計画を書く |
| 使う相手 | `concordia` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`targets` 10、`analyses` 600、`decompose` 120、`assemble` 30、`save` 10 の合計 770 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative` |
| 同時に進める数 | サービス全体で 8、LLM を使うものは 2。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `task` | 文字列 | 必須 | 1〜16384 文字 |
| `projects` | Project の配列 | 任意 | 1〜8 件。省くと、ドメインの索引から選ぶ |
| `llm` | 真偽 | 必須 | `false` なら、決まった規則だけで分ける |
| `document` | `"none"` \| `"markdown"` \| `"okf"` | 任意 | 既定は `none`。結果に文書を付ける |
| `save` | 真偽 | 任意 | 既定は `false` |

今の口は `llm` を省くと LLM を使う。新しい口では必須にし、時間と費用を呼ぶ側が決める。

### チェーンの形

```text
task-plan
├─ targets                              対象の project を決める
├─ analyses    after targets
│  └─ analysis × project の数 (上限 8、並列)
├─ decompose   after analyses           作業を分ける
├─ assemble    after decompose          規則、手本、重なりを付ける
└─ save        after assemble           (save が真のときだけ)
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `targets` | - | 必須 | `projects:Project[], questions:文字列[]` | `too-many-targets` (8 件を超える。再試行不可) | 自分 | 0.6 秒、上限 10 秒 |
| `analyses` | `targets` | 必須 | なし。結果は子にある | 子の失敗は `child-failed` | 自分 | 子による |
| `analysis`。`key` は project の ID | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `decompose` | `analyses` | 必須 | `source:"llm"\|"rules", steps:整数, fallbackReason:Name\|null` | なし。LLM が失敗したら規則で分け、`fallbackReason` に種類を入れる | `llm` が真なら LLM | LLM は 10 秒、上限 120 秒。規則は 0.1 秒 |
| `assemble` | `decompose` | 必須 | `plan:map, document:文字列\|null, truncated:真偽`。形は [domain plan](../feature/domain-plan.md) の `Plan` | なし | 自分 | 0.2 秒、上限 30 秒 |
| `save` | `assemble` | 任意 | `saved:Project[]` | `write-failed` (再試行可) | 自分 | 0.1 秒、上限 10 秒 |

- 深さは 3、単位の数は最大 14 (根 1、段 5、解析 8)。
- 対象が一つも見つからなければ、解析せずに `assemble` へ進み、`questions` だけの計画を返す。
- `targets` の結果は途中で使ってよい。計画は `assemble` が終わるまで使わない。

### 応答とエラー

`data` は `projects:Project[], source:"llm"|"rules", steps:整数, questions:文字列[], saved:真偽`。拒否は共通の拒否だけである。
`projects` に一つでも読めない project があれば、`ANATOMIA_FORBIDDEN` で全体を拒否する。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| `llm` が偽で、解析を使い回せる | 1 秒以内に `succeeded` |
| `llm` が真 | 1 秒で `pending`。`targets` の結果が入る。10 秒ほどで `succeeded` |
| LLM が 120 秒で答えない | `decompose` は規則で分けて `succeeded`、`fallbackReason` は `timed-out` |
| 二つの project の片方の解析が失敗する | もう片方の結果は残り、`decompose` は `skipped`、根は `failed` |
| 計画を書けない | 根は `succeeded`、`saved` が偽 |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/plan`。いつも対象のリポジトリに計画を書く |
| 今の相手 | Concordia (8 秒と 30 秒)、作業の前の hook |
| 変わること | 書くのは頼んだときだけになる。対象と、分け方と、書いた結果が別々に見える |
| 並べて動かす間 | `context.bundle.read` と同じ |

## change.verify

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 変更した側が、差分が規則、重なり、仕様、結び付き、書き方の 5 つの関門を通るかを知る |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし |
| 使う相手 | 作業の後の hook (移り先は未確定)。今の HTTP の口を直接呼ぶサービスは無い |
| `waitMs` | 1000 |
| `timeoutMs` | 1200000。`parse` 10、`analysis` 600、`cards` 300、`files` 120、`verdict` 10 の合計 1040 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 4。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `diff` | 文字列 | 必須 | 1〜786432 バイト。`diff --git` か `@@` を含む差分。差分でない文は受け付けない |
| `cards` | 真偽 | 任意 | 既定は `false`。`true` なら、LLM の要約を使って重なりを調べる |
| `session` | Id | 任意 | 記録に付ける、呼び出し元の作業の ID |

### チェーンの形

```text
change-verify
├─ parse                               差分をファイルに分ける
├─ analysis    after parse
├─ cards       after analysis          (cards が真のときだけ) ドメインの要約を用意する
├─ files       after cards か analysis
│  └─ file × ファイルの数 (上限 200、並列)
└─ verdict     after files             全体の判定
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `parse` | - | 必須 | `files:RepoPath[]` | `diff-invalid` (再試行不可) | 自分 | 0.1 秒、上限 10 秒 |
| `analysis` | `parse` | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `cards` | `analysis` | 任意 | `ready:整数, reused:整数, missing:整数` | `llm-unavailable` (再試行可)。失敗したら要約なしで調べる | LLM (ドメインごと、4 つまで並列) | 1〜60 秒、上限 300 秒 |
| `files` | `cards`、無ければ `analysis` | 必須 | `blocked:整数` | `unit-limit` (200 件を超える)、子の失敗は `child-failed` | 自分 | 上限 120 秒 |
| `file`。`key` は道筋の EntityKey | - | 必須 | `path:RepoPath, pass:真偽, gates:{ gate:Name, pass:真偽, severity:"block"\|"warn", anchors:文字列[], suggestion:文字列\|null }[]` | `source-unsupported` (その言語を読めない。再試行不可) | 自分 | 0.1 秒、上限 30 秒 |
| `verdict` | `files` | 必須 | `pass:真偽, gates:{ gate:Name, pass:真偽, blockedFiles:整数 }[], cardsMissing:整数` | なし | 自分 | 0.1 秒、上限 10 秒 |

- 深さは 3、単位の数は最大 206 (根 1、段 5、ファイル 200)。`unitLimit` の残りが足りないときも `unit-limit` とする。
- `anchors` は一つの関門で 50 件まで返す。
- 一つのファイルの失敗で、ほかのファイルは止めない。

### 応答とエラー

`data` は `verdict` の結果と、`sourceRevision:Revision` とする。関門を通らないことは失敗ではない。根は `succeeded` で、
`pass` が偽になる。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる、3 ファイルの差分 | 1 秒以内に `succeeded` |
| ファイルを変えた直後の大きな project | `pending` の後、push で終わる |
| 一つのファイルが読めない言語 | その `file` は `failed`、残りの結果は届く。`files` と根は `failed` |
| 差分でない文を渡す | `parse` が `diff-invalid`。`pass` は返らない |
| LLM が使えず、`cards` が真 | 根は `succeeded`、`cardsMissing` にドメインの数が入る |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/verify`。大きさの上限が無く、差分でない文にも `pass: true` を返す。設定によっては、ドメインの数だけ LLM を順に呼び、時間の上限が無い |
| 今の相手 | 作業の後の hook。CLI の `verify` と MCP の `anatomia.verify` は別の口として残す |
| 変わること | 差分でない文を通さない。ファイルごとに結果が見える。LLM は頼んだときだけ使う |
| 並べて動かす間 | hook が HTTP を使う間は残す |

## change.review.run

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | Revisor が、PR の差分のドメインと品質を、登録済みの解析に触れずに調べる |
| 口 | CLI `pr-review` (今)。サービス間 transport は `0x0a0d` |
| 認証と認可 | CLI は、起動した利用者の権限で動く。transport では、サービスの資格で確かめ、Revisor と Augur だけに許す |
| 副作用 | なし。表示用の束も、登録済みの解析の記録も変えない |
| 使う相手 | `revisor`、`augur` |
| `waitMs` | 1000 |
| `timeoutMs` | 1500000。`diff` 60、`analysis` 600、`checks` 300、`verdict` 120、`report` 10 の合計 1090 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | サービス全体で 2。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `worktree` | 文字列 | 必須 | 許した場所の下にある、作業ツリーの道筋。1〜1024 文字 |
| `base` | 文字列 | 任意 | 1〜256 文字の ref。省くと `origin/main`、`main`、`origin/master`、`master` の順に探す |
| `dualLayer` | `"advisory"` \| `"enforce"` | 任意 | 既定は `advisory` |
| `impactDepth` | 整数 | 任意 | 0〜5。既定は 0。1 以上なら、変わった関数を呼ぶ側を、その段数まで辿る |

### チェーンの形

```text
change-review
├─ diff                                 base との差を調べる
├─ analysis     after diff
├─ checks       after analysis
│  ├─ metrics
│  ├─ domains
│  ├─ structure
│  ├─ dual-layer
│  └─ impact                            (impactDepth が 1 以上のときだけ。ここまで並列)
├─ verdict      after checks            差分を 5 つの関門で確かめる
└─ report       after verdict
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `diff` | - | 必須 | `base:文字列, mergeBase:文字列, files:整数, anchors:整数` | `base-not-found` (再試行不可)、`git-failed` (再試行可) | 自分 (git) | 1 秒、上限 60 秒 |
| `analysis` | `diff` | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `metrics` | - | 必須 | `functions:整数, averageCyclomaticMilli:整数, maximumCyclomatic:整数` | なし | 自分 | 1 秒、上限 120 秒 |
| `domains` | - | 必須 | `targets:文字列[], unassigned:整数, overlap:整数, drift:整数` | なし | 自分 | 1 秒、上限 120 秒 |
| `structure` | - | 必須 | `violations:整数, cycles:整数, duplicates:整数, orphans:整数` | なし | 自分 | 2 秒、上限 180 秒 |
| `dual-layer` | - | 必須 | `pass:真偽, findings:整数` | `declaration-invalid` (再試行不可) | 自分 | 1 秒、上限 120 秒 |
| `impact` | - | 必須 | `anchors:文字列[], truncated:真偽` (最大 2000 件) | なし | 自分 | 0.5 秒、上限 120 秒 |
| `checks` | `analysis` | 必須 | なし。結果は子にある | 子の失敗は `child-failed` | 自分 | 上限 300 秒 |
| `verdict` | `checks` | 必須 | `pass:真偽, blockedFiles:整数` | なし。差分が空なら `pass` を真とする | 自分 | 1 秒、上限 120 秒 |
| `report` | `verdict` | 必須 | `report:map, truncated:真偽`。形は [PR 差分の解析](../feature/pr-diff-review.md) | なし | 自分 | 0.1 秒、上限 10 秒 |

深さは 3、単位の数は最大 11。平均の複雑度は、チェーンで小数を運べないので 1000 倍の整数で返す。

### 応答とエラー

`data` は `base:文字列, files:整数, pass:真偽, dualLayerPass:真偽`。許した場所の外の `worktree` は `ANATOMIA_FORBIDDEN` とする。
ほかは共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 差分が空 | 解析の後、`report` まで進み、`files` が 0 |
| 初めての大きな作業ツリー | 1 秒で `pending`。`diff` の結果、解析、検査の順に push が届く |
| `base` が無い | `diff` が `base-not-found`、残りは `skipped`、根は `failed` |
| 二層の宣言が壊れている | `dual-layer` が `declaration-invalid`。ほかの検査の結果は残る |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `anatomia pr-review --repo --base --json`。終わるまで何も出ない |
| 今の相手 | Revisor (10 分で打ち切る)、Augur (上限が無い) |
| 変わること | どこまで進んだかと、どの検査で止まったかが分かる。Augur は、呼ぶ側を辿るために CLI の `callers` を関数の数だけ起動しなくてよくなる (今は一回ごとに全体を解析し直す。2026-12-25 の実測で、467 ファイルなら 7.5 秒、4,810 ファイルなら 121 秒)。出力の JSON の形は CLI では変えない |
| 並べて動かす間 | CLI は残す |

## integral.search

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 調べる人が、関数、ドメイン、シーンのどれかを入口に、関わる処理と仕様を辿る |
| 口 | サービス間 transport |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし。LLM の判定は使い回しの記録に残る |
| 使う相手 | まだ無い。画面から使うときは `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600、`search` 60、`judge` 120 の合計 780 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 4、`judge` は全体で 2。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `entry` | `ref:文字列, scope:"function"\|"domain"\|"scene"` | 必須 | `ref` は 1〜512 文字 |
| `range` | map | 任意 | [integral search](../feature/integral-search.md) の範囲 |
| `judge` | 真偽 | 任意 | 既定は `false`。`true` なら LLM で絞る |

### チェーンの形

```text
integral-search
├─ analysis
├─ search    after analysis      決まった規則で辿る
└─ judge     after search        (judge が真のときだけ) 関わりの強さを判定する
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `search` | `analysis` | 必須 | `report:map, truncated:真偽`。形は feature の `IntegralReport`、経路は 200 件まで | `entry-not-found` (再試行不可)、`entry-ambiguous` (再試行不可。候補を結果に入れる) | 自分 | 0.3 秒、上限 60 秒 |
| `judge` | `search` | 任意 | `judged:整数, reused:真偽, paths:{ key:Id, relation:Name }[]` | `llm-unavailable`、`llm-bad-output` (再試行可) | LLM | 10〜60 秒、上限 120 秒 |

深さは 2、単位の数は最大 4。`search` の結果は確定なので、`judge` を待たずに表示してよい。

### 応答とエラー

`data` は `sourceRevision:Revision, paths:整数, judged:真偽`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| `judge` が偽で、解析を使い回せる | 1 秒以内に `succeeded` |
| `judge` が真 | 1 秒で `pending`、`search` の結果が入る。`judge` は push で届く |
| LLM が使えない | `judge` だけが `failed`、根は `succeeded`、`judged` が偽 |
| 入口が見つからない | `search` が `entry-not-found`、根は `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/integral`。判定まで終わるまで答えず、LLM の時間の上限が無い |
| 今の相手 | 公開のコードでは見つからない。CLI の `integral` は別の口として残す |
| 変わること | 判定を待たずに経路が見える |
| 並べて動かす間 | 使う相手が決まるまで、新しい口は作らない。今の口は、呼び出しが 14 日間無くなったら、消す承認を求める |

## corpus.search

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面の利用者が、文で処理やドメインを探す |
| 口 | 画面の `POST /api/operations/corpus.search` |
| 認証と認可 | 利用者のログイン。読む操作 |
| 副作用 | なし |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 300000。`load` 5、`interpret` 60、`candidates` 5、`rank` 60 の合計 130 秒に、順番待ちを足した |
| `retainMs` | 600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | サービス全体で 2。超えたら `CHAIN_BUSY` |

### 要求

`project:Project` (必須)、`query:文字列` (必須。1〜2000 文字)。

### チェーンの形

```text
corpus-search
├─ load                              準備した索引を読む
├─ interpret    after load           文を語と種類に直す
├─ candidates   after interpret      当たるものを集める
└─ rank         after candidates     並べ直して、理由を付ける
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `load` | - | 必須 | `entries:整数, sourceRevision:Revision, stale:真偽` | `not-prepared` (`project.view.prepare` を呼ぶ。再試行不可) | 自分 | 0.1 秒、上限 5 秒 |
| `interpret` | `load` | 必須 | `intent:文字列, keywords:文字列[], kinds:Name[]` | `llm-unavailable`、`llm-bad-output` (再試行可) | LLM | 5 秒、上限 60 秒 |
| `candidates` | `interpret` | 必須 | `items:map[]` (最大 60) | なし | 自分 | 0.1 秒、上限 5 秒 |
| `rank` | `candidates` | 任意 | `results:{ index:整数, reason:文字列 }[]` (最大 25) | `llm-unavailable`、`llm-bad-output` (再試行可) | LLM | 5 秒、上限 60 秒 |

深さは 2、単位の数は 5 で決まっている。候補が無ければ `rank` は LLM を呼ばず、空の結果で終わる。`candidates` は、並べ直す前の
仮の並びとして表示してよい。

### 応答とエラー

`data` は `intent:文字列, results:整数, ranked:真偽, stale:真偽`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 索引にあり、LLM が速い | 1 秒を超えるのがふつうで、`pending` の後に push で終わる |
| 1 秒以内に終わる (候補が 0 件で、`interpret` が速い) | `succeeded` の応答一つ |
| 並べ直しが失敗する | 根は `succeeded`、`ranked` が偽、候補は届いている |
| 索引が無い | `load` が `not-prepared` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/projects/:id/web/search`。LLM を二回待ってから答え、時間の上限が無い |
| 今の相手 | 管理パネル |
| 変わること | 候補が先に見える |
| 並べて動かす間 | 管理パネルが移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |
