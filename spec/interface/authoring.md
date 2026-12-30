---
title: ドメインの案と承認の API
type: interface
service: anatomia
domain: domain-modeling
status: planned
---

# ドメインの案と承認の API

ドメインの案を作り、人が承認した内容を保存し、その後の解析で残りを数える操作をまとめる。流れの正本は
[ドメイン発見](../feature/domain-discovery-workflow.md) と [ドメインの編成](../feature/domain-organization.md)、共通の決まりと
単位 `analysis` は [common.md](./common.md) である。操作の番号は [common.md](./common.md#番号) にあり、版はすべて 1 とする。

| 名前 | 使うとき | 今の口 |
|---|---|---|
| [`domain.draft.propose`](#domaindraftpropose) | 仕様からドメインの案を作る | `POST /api/projects/:id/flow/draft`、`POST /api/flow/draft` |
| [`domain.orphan.propose`](#domainorphanpropose) | どこにも属さない関数の群から、案を作る | `POST …/flow/orphan-proposals` |
| [`domain.change.apply`](#domainchangeapply) | 承認した内容を保存し、残りを数える | `POST …/flow/apply`、`…/flow/orphan-apply`、`…/domain-organization/gate-b`、`…/gate-c` |
| [`domain.organization.propose`](#domainorganizationpropose) | 編成の案を、決まった規則で作る | `POST …/domain-organization/proposals/spec`、`…/proposals/assignment` |
| [`spec.link.ratify`](#speclinkratify) | コードと仕様の結び付きを確定する | `POST …/spec-links/ratify` |
| [`test.suggestion.create`](#testsuggestioncreate) | 解析の事実を付けて、Augur に確かめ方の案を頼む | `POST …/test-suggestions` |
| [`refactoring.task.issue`](#refactoringtaskissue) | 直す案を、作業として外に出す | `POST …/refactoring-tasks` |

ここの 7 つは、Anatomia の画面からだけ呼ぶ。ほかのサービスの中継は通さず、サービス間 transport では受けない。利用者は Anatomia の
[ログイン](./common.md#画面からの操作)で確かめ、サービスの資格や、共有の token、ほかのサービスが代わりに付けた印では通さない。
ログインができるまでは、受け口に載せない。
`gate-a` (承認済みの案の保存) と、解析を待たない `knowledge/migration/*`、`proposals/reconciliation`、`proposals/review-notes` は
単発のままとし、形は [web.md](./web.md#domain-organization-と-knowledge) が正本になる。

## domain.draft.propose

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が、仕様から作ったドメインの案と、今の定義との差を見る |
| 口 | 画面の `POST /api/operations/domain.draft.propose` |
| 認証と認可 | 利用者のログイン。読む操作 |
| 副作用 | なし。案は保存しない |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`source` 60、`analysis` 600、`draft` 120、`reconcile` 10 の合計 790 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | サービス全体で 2。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `attachment` | `messageUrl:文字列, attachmentId?:文字列` | 任意 | Discord の添付から読むとき。省くと、project の仕様を使う |
| `llm` | 真偽 | 必須 | `false` なら、決まった規則だけで作る |

project を持たない道筋 (`repoPath`、`specPath`) は受けず、登録済みの project だけを対象にする。

### チェーンの形

```text
domain-draft
├─ source                         (attachment があるときだけ) 添付を読む
├─ analysis    after source
├─ draft       after analysis     案を作る
└─ reconcile   after draft        今の定義との差を出す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `source` | - | 必須 | `clauses:整数` | `attachment-not-found`、`attachment-too-large`、`attachment-ambiguous` (再試行不可)、`upstream-failed` (再試行可) | `discord` の添付の読み取り | 1 秒、上限 60 秒 |
| `analysis` | `source` があれば `source` | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `draft` | `analysis` | 必須 | `drafts:map[], source:"llm"\|"rules", model:文字列\|null` | `no-spec` (再試行不可)、`llm-unavailable`、`llm-bad-output` (再試行可) | `llm` が真なら LLM | 30 秒、上限 120 秒 |
| `reconcile` | `draft` | 必須 | `snapshotId:文字列, changes:{ name:文字列, kind:Name, locked:真偽 }[]` | なし | 自分 | 0.1 秒、上限 10 秒 |

深さは 2、単位の数は最大 5。`draft` の結果は案である。表示にだけ使い、`domain.change.apply` には `reconcile` の `snapshotId` と
一緒に渡す。

### 応答とエラー

`data` は `snapshotId:文字列, drafts:整数`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| `llm` が偽で、解析を使い回せる | 1 秒以内に `succeeded` |
| `llm` が真 | 1 秒で `pending`、30 秒ほどで `draft` と `reconcile` が push で届く |
| LLM が 120 秒で答えない | `draft` は `timed_out`、`reconcile` は `skipped`、根は `failed` |
| 添付が二つあり、選んでいない | `source` が `attachment-ambiguous`、根は `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST …/flow/draft` と `POST /api/flow/draft`。LLM が終わるまで答えず、時間の上限が無い |
| 今の相手 | 管理パネル |
| 変わること | project を登録してから使う形にそろう。どの段で止まったかが分かる |
| 並べて動かす間 | 管理パネルが移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## domain.orphan.propose

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が、どのドメインにも属さない関数の群について、ドメインと仕様の下書きをもらう |
| 口 | 画面の `POST /api/operations/domain.orphan.propose` |
| 認証と認可 | 利用者のログイン。読む操作 |
| 副作用 | なし。LLM の答えは使い回しの記録に残る |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 1500000。`analysis` 600、`investigate` 60、`proposals` 480 の合計 1140 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | サービス全体で 2。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `snapshotId` | 文字列 | 必須 | `project.view.read` の `orphans` で見た版 |
| `groups` | 文字列の配列 | 必須 | 1〜16 件。調べる群の ID |
| `minGroupFunctions` | 整数 | 任意 | 1〜100。既定は 3 |

### チェーンの形

```text
domain-orphan
├─ analysis
├─ investigate    after analysis        今の群を調べ、版を確かめる
└─ proposals      after investigate
   └─ proposal × 群の数 (上限 16。同時に進めるのは 4)
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `investigate` | `analysis` | 必須 | `snapshotId:文字列, groups:{ id:文字列, functions:整数 }[]` | `gate-a-required`、`snapshot-stale` (再試行不可) | 自分 | 0.2 秒、上限 60 秒 |
| `proposals` | `investigate` | 必須 | `proposed:整数` | なし。子が全部失敗したら `child-failed` | 自分 | 子による。上限 480 秒 |
| `proposal`。`key` は群の EntityKey | - | 任意 | `group:文字列, domain:map, spec:文字列, reused:真偽` | `group-not-found` (再試行不可)、`llm-unavailable`、`llm-bad-output` (再試行可) | LLM | 30 秒、上限 120 秒 |

深さは 3、単位の数は最大 20。一つの群の失敗で、ほかの群は止めない。結果は案である。

### 応答とエラー

`data` は `snapshotId:文字列, proposed:整数, failed:文字列[]`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 全部の群の答えが使い回せる | 1 秒以内に `succeeded` |
| 4 つの群を新しく調べる | 1 秒で `pending`、群ごとに push が届く |
| 一つの群だけ LLM が失敗する | 根は `succeeded`、`failed` に 1 件 |
| 見た後にコードが変わった | `investigate` が `snapshot-stale`、根は `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST …/flow/orphan-proposals`。全部の群が終わるまで答えない |
| 今の相手 | 管理パネル |
| 変わること | 群ごとに届く。一つの失敗で全部を失わない |
| 並べて動かす間 | `domain.draft.propose` と同じ |

## domain.change.apply

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が承認したドメインの変更を保存し、まだ属していない関数を数え直す |
| 口 | 画面の `POST /api/operations/domain.change.apply` |
| 認証と認可 | 利用者のログイン。その人の操作を承認とする。書く操作 |
| 副作用 | `kind` に応じて、ドメインの定義、仕様の下書き、承認の印、ドメイン知識の記録を書く |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 1800000。`check` 660、`commit` 30、`registry` 10、`residual` 660 の合計 1360 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`commit` を始めたら、`commit` は最後まで進める |
| 同時に進める数 | project ごとに 1。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `kind` | `"drafts"` \| `"orphans"` \| `"assignment"` \| `"semantic"` | 必須 | 今の口の `flow/apply`、`flow/orphan-apply`、`gate-b`、`gate-c` に当たる |
| `expected` | 文字列 \| null | 必須 | `drafts` と `orphans` は `snapshotId`、ほかは `expectedHead` |
| `reviewRef` | 文字列 | `assignment` と `semantic` で必須 | 1〜256 文字。承認の記録の場所 |
| `body` | map | 必須 | `kind` ごとの内容。形は feature の文書が正本 |

仕様を書く先は、project の仕様の場所の下だけに限る。外へ出る道筋は `ANATOMIA_INVALID_ARGUMENT` とする。

### チェーンの形

```text
domain-change
├─ check                           今の版と同じかを確かめる
│  └─ analysis                     (kind が drafts か orphans のときだけ)
├─ commit       after check        承認した内容を一度に保存する
├─ registry     after commit       project の設定を保存する
└─ residual     after registry     残りを数える
   └─ analysis
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `check` | - | 必須 | `actual:文字列\|null` | `snapshot-stale`、`head-conflict`、`gate-a-required`、`override-required` (結果に名前。どれも何も書いていない。再試行不可) | 自分 | 0.1 秒、上限 660 秒 |
| `analysis` (`check` の子) | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `commit` | `check` | 必須 | `written:RepoPath[], transactionId:文字列\|null, knowledgeHead:文字列\|null` | `write-failed` (書いた分を戻す。再試行可)、`head-conflict` | 自分 | 0.1 秒、上限 30 秒 |
| `registry` | `commit` | 任意 | なし。保存できたかは状態で分かる | `write-failed` (再試行可) | 自分 | 0.1 秒、上限 10 秒 |
| `residual` | `registry` | 任意 | `orphanFunctions:整数, groups:整数, snapshotId:文字列` | 子の失敗は `child-failed` (再試行可。保存は済んでいる) | 自分 | 上限 660 秒 |
| `analysis` (`residual` の子) | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |

- 深さは 3、単位の数は最大 7。
- `commit` は、全部を書くか、何も書かないかのどちらかになる。戻せなかったときだけ `effect` を `partial` とし、`written` に残った
  ファイルを入れる。
- `registry` の失敗では `residual` を止めない。チェーンの決まりでは、任意の兄弟の失敗の後も、待っていた単位は始まる。

### 応答とエラー

`data` は `written:RepoPath[], knowledgeHead:文字列|null, registrySaved:真偽, residual:整数|null`。`commit` が済めば、後の単位が
失敗しても根は `succeeded` とする。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 状態 | 出来事 | 次の状態 | 残るもの |
|---|---|---|---|
| 承認前 | 版が同じ承認 | 保存済み | 定義、仕様、承認の印か記録 |
| 承認前 | 版が違う承認 | 承認前 | 変わらない。`snapshot-stale` か `head-conflict` |
| 保存済み | 残りを数える所で失敗 | 保存済み | `project.view.read` の `orphans` で数え直せる |

| 入力・状況 | 期待結果 |
|---|---|
| 小さな project の `assignment` | 数秒かかるので、`pending` の後に push で終わる。`commit` の結果が先に届く |
| 1 秒以内に全部終わる | `succeeded` の応答一つ |
| 解析が 170 秒かかる | `commit` の後、`residual` を待たずに画面は次へ進める |
| 残りを数える解析が失敗する | 根は `succeeded`、`residual` が `null` |
| 二人が同じ版を同時に承認する | 一人は `succeeded`、もう一人は `CHAIN_BUSY` か `snapshot-stale` |
| `commit` の直後に再起動する | 続きから進む。二度は書かない |
| ログインしていない | `CHAIN_UNAUTHENTICATED` (401) |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 4 つの POST。`flow/*` は解析し直す前後で 2〜3 回待たせ、保存だけ済んだときに 202 を返す。`gate-b` と `gate-c` は、保存の後の解析に失敗すると、保存が済んでいても失敗と答える |
| 今の相手 | 管理パネル (`flow/*`) と、`/domain-organization/:id` の画面 (`gate-a`、`gate-b`)。`gate-c` を呼ぶ所は、公開のコードでは見つからない |
| 変わること | 保存が済んだことが先に届く。`confirmApply` は無くなり、ログインした利用者の操作が承認になる |
| 並べて動かす間 | 両方の画面が移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## domain.organization.propose

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が、仕様とコードから、編成の案を決まった規則で作る |
| 口 | 画面の `POST /api/operations/domain.organization.propose` |
| 認証と認可 | 利用者のログイン。読む操作 |
| 副作用 | なし |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600 と `propose` 60 の合計 660 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 4。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `kind` | `"spec"` \| `"assignment"` | 必須 | |
| `anchor`、`domain` | 文字列、EntityId | `assignment` で必須 | 移す関数と、移す先 |
| `limit`、`after` | 整数、文字列 | 任意 | 1〜200 (既定 100)。`spec` の続きを読む |

### チェーンの形

```text
domain-organization-propose
├─ analysis
└─ propose    after analysis
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `propose` | `analysis` | 必須 | `proposals:map[], expectedHead:文字列\|null, next:文字列\|null` | `anchor-not-found`、`domain-not-found` (再試行不可) | 自分 | 0.2 秒、上限 60 秒 |

深さは 2、単位の数は 3 で決まっている。LLM は使わない。

### 応答とエラー

`data` は `sourceRevision:Revision, expectedHead:文字列|null, total:整数, next:文字列|null`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる | 1 秒以内に `succeeded` |
| ファイルを変えた直後 | `pending` の後、push で終わる |
| 無い関数を渡す | `propose` が `anchor-not-found`、根は `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST …/proposals/spec` (全部を一度に返し、2.1 MB になったことがある) と `…/proposals/assignment` |
| 今の相手 | `/domain-organization/:id` の画面 |
| 変わること | 続きを `next` で読む |
| 並べて動かす間 | 画面が移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## spec.link.ratify

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が、コードと仕様の節の結び付きを確定する |
| 口 | 画面の `POST /api/operations/spec.link.ratify` |
| 認証と認可 | 利用者のログイン。その人の操作を承認とする。書く操作 |
| 副作用 | 確定した結び付きを project の宣言に書く |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600 と `commit` 30 の合計 630 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 1。超えたら `CHAIN_BUSY` |

### 要求

`project:Project`、`links:{ from:文字列, to:EntityId }[]` (1〜100 件)。どちらも必須。

### チェーンの形

```text
spec-link-ratify
├─ analysis
└─ commit    after analysis     全部を確かめてから、一度に書く
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `commit` | `analysis` | 必須 | `added:整数, already:整数` | `anchor-not-found`、`clause-not-found` (何も書いていない。再試行不可)、`write-failed` (再試行可) | 自分 | 0.1 秒、上限 30 秒 |

深さは 2、単位の数は 3 で決まっている。

### 応答とエラー

`data` は `added:整数, already:整数`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる | 1 秒以内に `succeeded` |
| ファイルを変えた直後 | `pending` の後、push で終わる |
| 一つの節が無い | `commit` が `clause-not-found`。ほかの結び付きも書かない |
| 同じ結び付きを二度確定する | `succeeded`、`already` に数が入る |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST …/spec-links/ratify`。一件ずつ |
| 今の相手 | 公開のコードでは見つからない。CLI の `links ratify` は別の口として残す |
| 変わること | まとめて確定できる |
| 並べて動かす間 | 使う相手が決まるまで、新しい口は作らない。今の口は、呼び出しが 14 日間無くなったら、消す承認を求める |

## test.suggestion.create

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が、解析の事実を踏まえた、確かめ方の案をもらう |
| 口 | 画面の `POST /api/operations/test.suggestion.create` |
| 認証と認可 | 利用者のログイン。読む操作 |
| 副作用 | なし |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`analysis` 600、`facts` 60、`plan` 60 の合計 720 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false` |
| `cancel` | `cooperative` |
| 同時に進める数 | サービス全体で 4。超えたら `CHAIN_BUSY` |

### 要求

`project:Project` (必須)、`objective:文字列` (任意。1〜2000 文字)、`change:{ diff?:文字列, changedFiles?:RepoPath[] }` (任意。
`diff` は 786432 バイト、`changedFiles` は 200 件まで)、`focus:map` (任意。形は [集中的テスト](../feature/focused-testing.md))。

### チェーンの形

```text
test-suggestion
├─ analysis
├─ facts    after analysis     言語、枠組み、重点のドメインを調べる
└─ plan     after facts        Augur に頼む
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `analysis` | - | 必須 | 共通の単位 | 同左 | 自分 | 上限 600 秒 |
| `facts` | `analysis` | 必須 | `languages:Name[], runners:Name[], raised:文字列[]` | `focus-invalid` (再試行不可) | 自分 | 0.5 秒、上限 60 秒 |
| `plan` | `facts` | 必須 | `plan:map`。形は Augur の `augur plan` の出力 | `augur-unavailable`、`augur-failed` (再試行可)、`augur-bad-output` (再試行不可) | Augur の CLI `plan` | 0.3 秒、上限 60 秒 |

深さは 2、単位の数は 4 で決まっている。`plan` は案で、試験は動かさない。

### 応答とエラー

`data` は `suggestions:整数, raised:文字列[]`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる | 1 秒以内に `succeeded` か、`pending` の後の push |
| C++ の project | `facts` の `languages` に `cpp` が入り、その言語の案になる |
| Augur が入っていない | `plan` が `augur-unavailable`、根は `failed`。`facts` の結果は残る |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST …/test-suggestions`。Augur の CLI を最大 10 分待つ。どの project でも、TypeScript、Hono、Vitest、npm として頼む |
| 今の相手 | 管理パネル |
| 変わること | 実際の言語で案が出る。`diff` と `changedFiles` は、解析と同じ版のものを渡す |
| 並べて動かす間 | 管理パネルが移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |

## refactoring.task.issue

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が選んだ直す案を、作業を管理するサービスに登録する |
| 口 | 画面の `POST /api/operations/refactoring.task.issue` |
| 認証と認可 | 利用者のログイン。その人の操作を承認とする。書く操作 |
| 副作用 | 外のサービスに作業が一つでき、ドメイン知識の記録に対応が残る |
| 使う相手 | `browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 120000。`check` 10、`issue` 30、`record` 10 の合計 50 秒に、余裕を足した |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`issue` を始めた後は、`record` まで進める |
| 同時に進める数 | project ごとに 1。超えたら `CHAIN_BUSY` |

### 要求

`project:Project`、`proposalId:文字列` (1〜256 文字)。どちらも必須。

### チェーンの形

```text
refactoring-task
├─ check                   案が今も有効で、まだ出していないかを確かめる
├─ issue     after check   外に登録する
└─ record    after issue   対応を残す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `check` | - | 必須 | `alreadyIssued:真偽` | `not-prepared`、`proposal-inactive` (再試行不可) | 自分 | 0.1 秒、上限 10 秒 |
| `issue` | `check` | 必須 | `taskId:文字列` | `sink-unconfigured` (再試行不可)、`sink-failed` (再試行可)、`sink-rejected` (再試行不可) | 作業を管理するサービス (相手は未確定) | 1 秒、上限 30 秒 |
| `record` | `issue` | 必須 | `knowledgeHead:文字列` | `record-failed` (外の作業は残る。`effect` は `partial`。再試行可) | 自分 | 0.1 秒、上限 10 秒 |

- 深さは 2、単位の数は 4 で決まっている。
- 外への要求には `proposalId` から決まる冪等の鍵を付け、二度届いても作業が増えないようにする。
- 時間切れのときは、外の作業ができたかが分からないので、`effect` を `unknown` とする。

### 応答とエラー

`data` は `proposalId:文字列, taskId:文字列`。拒否は共通の拒否だけである。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 相手がすぐ答える | 1 秒以内に `succeeded` |
| 相手が 10 秒かかる | 1 秒で `pending`、push で終わる |
| 登録の後、記録に失敗する | `record` が `record-failed`、`effect` は `partial`。やり直すと同じ作業を使う |
| 前に出した案をもう一度出す | 新しく作らず、前の `taskId` を返す |
| 相手の場所が設定されていない | `issue` が `sink-unconfigured` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST …/refactoring-tasks`。失敗の理由によらず 503 と同じ文を返す |
| 今の相手 | 管理パネル。外の相手は `MEMORIA_TASK_URL` か `CONCORDIA_TASK_WORKFLOW_URL` だが、この形を受ける口は、公開のコードでは見つからない |
| 変わること | 相手が無いことと、相手の失敗を見分けられる |
| 並べて動かす間 | 受ける相手が決まるまで、新しい口は作らない |
