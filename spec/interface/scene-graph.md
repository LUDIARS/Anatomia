---
title: シーングラフの API
type: interface
service: anatomia
domain: static-anatomy
status: planned
---

# シーングラフの API

コードから導いたシーンと、その間の包含と遷移を返す。Praeforma のチェーンの子として動くことを前提にする。
シーンの ID、導き方、保存の決まりは [シーン導出](../feature/scene-derivation.md)、共通の決まりは [common.md](./common.md) が正本である。

| 名前 | 使うとき |
|---|---|
| [`scene.graph.read`](#scenegraphread) | 今のコードのシーングラフを見る。何も書かない |
| [`scene.graph.sync`](#scenegraphsync) | 導いた結果を、ドメイン知識の記録に正本として残す |

## scene.graph.read

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | Praeforma が、仕様の画面と突き合わせるシーングラフを、出来た所から表示する |
| 口 | サービス間 transport `0x0a01` |
| 版 | 1。項目の追加は互換、単位の `name` と `result` の意味の変更は互換でない |
| 認証と認可 | サービスの資格。読む操作 |
| 副作用 | なし。導き直した結果も保存しない (解析の使い回しの記録は残る) |
| 使う相手 | `praeforma` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`after` でつながる上限の合計 760 秒 (`manifest` 10、`definitions` 690、`graph` 30、`scene-detail` 30) に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `false`。副作用が無いので、消えたら新しい `chain` でやり直せる |
| `cancel` | `cooperative`。ほかのチェーンも待っている解析は続ける |
| 同時に進める数 | project ごとに 4。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `scenes` | EntityId の配列 | 任意 | 1〜32 件、重複なし。省くと、すべてのシーンを ID の順に返す |
| `after` | EntityId | 任意 | 前の結果の `next`。`scenes` と一緒には使えない |
| `detail` | 真偽 | 任意 | 既定は `true`。`false` なら `scene-detail` を作らない |

### チェーンの形

```text
scene-graph
├─ manifest                                保存済みのシーンの記録を読み、今のコードと同じ版かを確かめる
├─ definitions   after manifest            使うシーンの定義を決める
│  ├─ analysis                             (版が違うか記録が無いときだけ) 今のコードを解析する
│  └─ derive     after analysis            (同上) シーンを導く。保存はしない
└─ graph         after definitions         シーンと、包含と遷移を返す
   └─ scene-detail × シーンの数 (上限 32、並列)   一つのシーンの中身を返す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `manifest` | - | 必須 | `present:真偽, stale:真偽, staleReasons:Name[], knowledgeHead:文字列\|null` | `source-unreadable` (再試行不可) | 自分 | 0.1〜1 秒、上限 10 秒 |
| `definitions` | `manifest` | 必須 | `basis:"canonical"\|"derived", sourceRevision:Revision, total:整数, tombstones:整数` | 子の失敗は `child-failed` | 自分 | 子による。上限 690 秒 |
| `analysis` | - | 必須 | [共通の単位](./common.md#共通の単位-analysis)のとおり | 同左 | 自分 | 上限 600 秒 |
| `derive` | `analysis` | 必須 | `scenes:整数, added:整数, removed:整数` (保存済みの記録との差) | `derive-conflict` (参照があいまい、または ID が重なる。再試行不可)、`source-changed` (解析の後に変わった。再試行可) | 自分 | 1 秒、上限 90 秒 |
| `graph` | `definitions` | 必須 | 下の「グラフの結果」 | `unit-limit` (詳細が 32 件を超える。結果は返す)、`cursor-invalid` (`after` が今の一覧に無い。再試行不可) | 自分 | 0.1 秒、上限 30 秒 |
| `scene-detail`。`key` はシーンの EntityKey | - | 任意 | 下の「シーンの結果」 | `scene-not-found` (指定した ID が無い。再試行不可)、`result-too-large` (指定したシーンが `graph` の結果に収まらない。分けて呼ぶ。再試行不可) | 自分 | 0.1 秒、上限 30 秒 |

- 深さは 3。単位の数は最大 38 (根 1、段 3、`definitions` の子 2、詳細 32)。Praeforma が深さ 3 の単位 (`1.4.2` など) から
  呼んでも、深さ 5 で収まる。必ず作る単位は 4 とし、`unitLimit` がそれより小さければ `CHAIN_LIMIT_EXCEEDED` で拒否する。
- `scene-detail` の数は、32 と、`unitLimit` の残りの小さい方を超えない。超えるときは `graph` を `unit-limit` で `failed` にし、
  詳細を一つも作らない。グラフの結果は返すので、呼び出し元は `scenes` で分けて出し直すか、`detail` を `false` にする。
- 失敗しても、並列の `scene-detail` は止めない。
- 途中の結果は、そのまま表示してよい。`basis` が `derived` の間は、保存済みの正本と違うことを画面に出す。
- どの単位も `effect` は `none` になる。

グラフの結果:

| 項目 | 型 | 内容 |
|---|---|---|
| `scenes` | 配列、最大 500 件 | `id:EntityId, key:EntityKey, label:文字列, kind:文字列, origin:"static-code"\|"engine-asset"\|"route"\|"workflow", description:文字列\|null, anchor:(Anchor と detector:文字列, reason:文字列)\|null` |
| `edges` | 配列、最大 2000 件 | `from:EntityId, to:EntityId, kind:"contains"\|"transitions"`。`from` が `scenes` にあるものだけ |
| `next` | EntityId \| null | 続きがあるとき、次の `after`。二つの上限と、[一つの結果の大きさ](./common.md#大きさ)に収まる所で切る。一つのシーンとその `edges` は同じ結果に入れる。最初のシーンの `edges` だけで上限を超えるときは、収まる分だけ返す |

- `label` と `description` は、人の注記があればそれを優先する。
- `label` は 256 文字、`description` は 1000 文字、`kind`、`detector`、`reason` は 256 文字を超えた分を切る。
- 消えたシーン (`tombstone`) は `scenes` に入れず、数を `definitions` の `tombstones` で返す。

シーンの結果:

| 項目 | 型 | 内容 |
|---|---|---|
| `id` | EntityId | |
| `domains` | EntityId の配列、最大 100 件 | そのシーンで動くコードの持ち主のドメイン |
| `specClauses` | EntityId の配列、最大 100 件 | 動くコードが結び付く仕様の節 |
| `elements` | 配列、最大 50 件 | `id:EntityId, label:文字列, anchor:Anchor` |
| `entrySymbols`、`reachedSymbols` | 整数 | 入口の関数と、そこから届く関数の数。関数の一覧は返さない |
| `truncated` | 真偽 | どれかの配列を上限で切ったか |

### やりとりの例

Praeforma が、体系を組み立てるチェーンの単位 `1.4.2` から呼ぶ。要求の `params`:

```json
{ "ctx": { "chain": "c-81", "call": "1.4.2", "unitLimit": 8, "waitMs": 400 }, "project": "sample", "detail": false }
```

記録が古いときの最初の応答。`definitions` の下に `analysis` と `derive` が付く:

```json
{
  "chain": "c-81", "call": "1.4.2", "seq": 9, "chainState": "pending",
  "trace": [
    { "unit": "1.4.2", "name": "scene-graph", "status": "running", "seq": 1 },
    { "unit": "1.4.2.3", "name": "graph", "after": "1.4.2.2", "status": "accepted", "seq": 4 },
    { "unit": "1.4.2.1", "name": "manifest", "status": "succeeded", "seq": 5,
      "result": { "present": true, "stale": true, "staleReasons": ["source-revision-mismatch"], "knowledgeHead": "sha256:4d…" } },
    { "unit": "1.4.2.2", "name": "definitions", "after": "1.4.2.1", "status": "running", "seq": 6 },
    { "unit": "1.4.2.2.2", "name": "derive", "after": "1.4.2.2.1", "status": "accepted", "seq": 8 },
    { "unit": "1.4.2.2.1", "name": "analysis", "status": "running", "seq": 9 }
  ]
}
```

最後の push の `data` は次の形になる。`graph` の結果は、その前の push で先に届く:

```json
{ "basis": "derived", "sourceRevision": "sha256:9b…", "knowledgeHead": "sha256:4d…", "total": 5, "next": null, "failed": [] }
```

- `staleReasons` は `project-id-mismatch`、`knowledge-head-mismatch`、`source-revision-mismatch`、
  `definition-fingerprint-mismatch` (今の口と同じ名前)。記録が無ければ `present` が偽で、`staleReasons` は空になる。
- 必ず作る単位は 4、`analysis` と `derive` で 6 になる。`detail: false` で呼ぶなら `unitLimit` は 6 以上にする。

### 応答とエラー

`data` は `succeeded` のときだけ入れる。

| 項目 | 型 | 内容 |
|---|---|---|
| `basis` | `"canonical"` \| `"derived"` | 保存済みの正本か、今導いたものか |
| `sourceRevision` | Revision | この結果の元のコードの版 |
| `knowledgeHead` | 文字列 \| null | `scene.graph.sync` に渡す `expectedHead` |
| `total` | 整数 | 消えたものを除く、シーンの数 |
| `next` | EntityId \| null | `graph` と同じ |
| `failed` | EntityId の配列 | 詳細を返せなかったシーン |

拒否は[共通の拒否](./common.md#要求を拒否する-code)だけである。根の失敗は `child-failed` とする。

### 状態と受け入れケース

固有の状態は無い。受付、読み直し、取消、期限はチェーンの仕様の「状態と操作」に従う。

| 入力・状況 | 期待結果 |
|---|---|
| 保存済みの記録が今のコードと同じ版で、シーンが 5 件 | 1 秒以内に `succeeded`。`basis` は `canonical`。`analysis` と `derive` は木に無い |
| 記録が古く、解析に 170 秒かかる | 1 秒で `pending`。`manifest` の結果 (`stale` が真) が入る。`analysis`、`derive`、`graph`、詳細が push で届き、`basis` は `derived` |
| 5 つのシーンを指定し、一つが無い | 根は `succeeded`。`failed` に 1 件、残りの 4 件の結果が届く |
| シーンが 40 件あり、`scenes` を省く | `graph` は `unit-limit` で `failed`、結果に 40 件が入る。根は `failed`。`detail: false` か 32 件ずつなら `succeeded` |
| シーンが 1200 件あり、`detail` が `false` | 500 件と `next`。3 回で全部読める |
| シーンの参照があいまい | `derive` が `derive-conflict`、`definitions` は `child-failed`、`graph` は `skipped`。`manifest` の結果は残る |
| 解析の途中で Praeforma が切れる | 仕事は続く。1 時間以内に `ReadChain` で読める |
| 登録した場所が消えている | `manifest` が `source-unreadable`。シーン 0 件の成功にはならない |
| 読んだ後 | ドメイン知識の記録と、生成した文書は変わっていない |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `GET /api/projects/:id/scenes`。保存済みの記録だけを返し、古ければ `stale: true`、無ければ空の一覧を返す。解析はしない |
| 今の相手 | Praeforma の `server/src/lib/anatomia-scenes.ts` と `native/src/pf/areas/a07_anatomia/scenes.cpp` (15 秒で 502)、`/scene-knowledge/:id` の画面 |
| 変わること | 古いときや無いときも、今のコードから導いたグラフが届く。関数の ID の一覧は件数だけになる。`merged`、`derived`、`manual` は無くなる。登録が無い project は 404 ではなく `ANATOMIA_FORBIDDEN` になる |
| 並べて動かす間 | Praeforma が移った後も、画面が使う間は残す。どちらの呼び出しも 14 日間無くなったら、消す承認を求める |

## scene.graph.sync

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 利用者が、導いたシーングラフを正本として残す |
| 口 | サービス間 transport `0x0a02` |
| 版 | 1 |
| 認証と認可 | サービスからは、サービスの資格と、操作した利用者の証明。画面からは、利用者のログイン。書く操作 |
| 副作用 | ドメイン知識の記録に一件足し、`scene-manifest.json`、`scene-edges.jsonl`、`scenes/*.md` を作り直す |
| 使う相手 | `praeforma`、`browser` ([画面から直接](./common.md#画面からの操作)) |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`head-check` 10、`definitions` 690、`commit` 30、`projection` 60 の合計 790 秒に、順番待ちを足した |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`commit` を始めた後は、最後まで進める |
| 同時に進める数 | project ごとに 1。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Project | 必須 | 登録済みの project |
| `expectedHead` | 文字列 \| null | 必須 | `scene.graph.read` の `knowledgeHead`。記録がまだ無ければ `null` |

今の口の `confirmSync` は使わない。この操作を呼ぶことが、保存の指示になる。

利用者の証明の確かめ方は AIFormat の `service-transport.md` で未確定なので、決まるまで、本番の常駐はこの操作をいつも
`ANATOMIA_UNAUTHENTICATED` で断る。証明の無い要求を、利用者のいない要求として通すことはしない。

### チェーンの形

```text
scene-graph-sync
├─ head-check                              記録の先頭が expectedHead と同じかを確かめる
├─ definitions   after head-check          今のコードからシーンを導く
│  ├─ analysis
│  └─ derive     after analysis
├─ commit        after definitions         記録に一件足す
└─ projection    after commit              文書を作り直す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `head-check` | - | 必須 | `knowledgeHead:文字列\|null` | `head-conflict` (先に別の保存があった。再試行不可) | 自分 | 0.1 秒、上限 10 秒 |
| `definitions`、`analysis`、`derive` | `head-check` ほか | 必須 | `scene.graph.read` と同じ。`basis` は必ず `derived` | 同じ | 自分 | 上限 690 秒 |
| `commit` | `definitions` | 必須 | `transactionId:文字列, knowledgeHead:文字列, unchanged:真偽` | `head-conflict`、`source-changed` (どちらも何も書いていない)、`write-failed` (再試行可) | 自分 | 0.1 秒、上限 30 秒 |
| `projection` | `commit` | 任意 | `files:整数` | `projection-failed` (記録は残っている。再試行可) | 自分 | 0.5 秒、上限 60 秒 |

- 深さは 3、単位の数は 7 で決まっている。
- `commit` は一つの記録として足すので、途中までの状態は残らない。成功したら `effect` は `committed` になる。
- `transactionId` は内容と前の先頭から決まる。途中で再起動したら、記録に同じ ID があるかを見て、あれば成功として続ける。
- 導いた結果が記録と同じなら、何も足さずに `unchanged` を真とする。

### 応答とエラー

`data` は `transactionId:文字列, knowledgeHead:文字列, scenes:整数, projectionsStale:真偽`。`projection` が失敗しても根は
`succeeded` とし、`projectionsStale` を真とする。拒否は[共通の拒否](./common.md#要求を拒否する-code)だけである。

### 状態と受け入れケース

| 状態 | 出来事 | 次の状態 | 残るもの |
|---|---|---|---|
| 記録の先頭が A | `expectedHead` が A の保存 | 先頭が B | 記録と文書 |
| 記録の先頭が B | `expectedHead` が A の保存 | B のまま | 変わらない。`head-conflict` |

| 入力・状況 | 期待結果 |
|---|---|
| 解析を使い回せる小さな project | 1 秒以内に `succeeded` |
| 解析に 170 秒かかる | `pending` の後、push で終わる。その間も `scene.graph.read` は答える |
| 導いている間に、別の保存が先に入る | `commit` が `head-conflict`、`projection` は `skipped`。記録は先の保存のまま |
| 導いている間に、コードが変わる | `commit` が `source-changed`。何も書かない |
| 文書の書き込みに失敗する | 根は `succeeded`、`projectionsStale` が真。もう一度呼ぶと `unchanged` で文書だけを作り直す |
| `commit` の直後に再起動する | 再起動の後に続きから進み、記録は一件だけ |
| 同じ `chain` と `call` で二度届く | 一度だけ実行し、同じ封筒を返す |
| `expectedHead` が無い | `ANATOMIA_INVALID_ARGUMENT` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/projects/:id/scenes/sync` (`confirmSync`、`expectedHead`)。終わるまで答えず、時間の上限が無い。`expectedHead` を省くと 409 |
| 今の相手 | `/scene-knowledge/:id` の画面 |
| 変わること | 1 秒で受付が返る。衝突と、要求の誤りを `error.kind` と `code` で見分けられる |
| 並べて動かす間 | 画面が移るまで残し、呼び出しが 14 日間無くなったら、消す承認を求める |
