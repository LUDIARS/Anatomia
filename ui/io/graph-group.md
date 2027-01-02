# まとまりの中 (`graph-group`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#graph-group`

受け取る値 (`#graph-group?名前=値`): `project`、`key`

必須パーツ:

- `slice-view`: まとまりの中のつながりと、ブランチで変えた所の広がりを見ます。

## 読む

### `view.manifest.read`

見る用意ができているか。段は `read`。使うパーツ: `view-status`

今の口: `GET /api/projects/:id/web/manifest`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `prepared` | 真偽 | 必ず |
| `preparedAt` | ISO 8601 の時刻 | 無い時がある |
| `stale` | 真偽 | 無い時がある |

断り:

- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

`stale` は、作った後にコードが変わった印。

### `view.graph-slice.read`

まとまり 1 つの中の、関数かクラスのつながり。段は `read`。使うパーツ: `slice-graph`、`slice-graph-diff`、`slice-view`

今の口: `GET /api/projects/:id/web/graph-slice/:mode/:key`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `mode` | `function` `class` | 必須 | `{$state.mode}`、`{$props.mode}` |
| `key` | 文字、200 文字まで | 必須 | `{$props.key}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `data.boundary` | 並び | 必ず |
| `data.boundary[].id` | 文字 | 必ず |
| `data.boundary[].label` | 文字 | 必ず |
| `data.edges` | 並び | 必ず |
| `data.name` | 文字 | 必ず |
| `data.nodes` | 並び | 必ず |
| `data.nodes[]._meta.coupling` | 整数 | 必ず |
| `data.nodes[]._meta.crossDomainDepth` | 整数 | 必ず |
| `data.nodes[]._meta.cyclomatic` | 整数 | 必ず |
| `data.nodes[]._meta.domain` | 文字 | 必ず |
| `data.nodes[]._meta.domainOverlap` | 整数 | 必ず |
| `data.nodes[]._meta.fanIn` | 整数 | 必ず |
| `data.nodes[]._meta.fanOut` | 整数 | 必ず |
| `data.nodes[]._meta.file` | 文字 | 必ず |
| `data.nodes[]._meta.kind` | 文字 | 必ず |
| `data.nodes[]._meta.lifecycle` | 文字 (空あり) | 必ず |
| `data.nodes[]._meta.lifecyclePhase` | 文字 (空あり) | 必ず |
| `data.nodes[]._meta.line` | 整数 | 必ず |
| `data.nodes[].id` | 文字 | 必ず |
| `data.nodes[].label` | 文字 | 必ず |
| `data.totalEdgeCount` | 整数 | 必ず |
| `data.totalNodeCount` | 整数 | 必ず |

1 件も無い時: 「中に物がないか、絞り込みに当たる物がありません。」、「外とのつながりはありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

行の番号は 0 から数えた物が返る。

### `view.graph.read`

関数のまとまりと、その間のつながり。段は `read`。使うパーツ: `slice-view`

今の口: `GET /api/projects/:id/web/graph`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `data.groups[].functionCount` | 整数 | 必ず |
| `data.groups[].key` | 文字 | 必ず |
| `data.groups[].name` | 文字 | 必ず |

1 件も無い時: 「このまとまりは開けません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

### `project.branch.list`

比べる元に選べるブランチ。段は `read`。使うパーツ: `slice-view`

今の口: `GET /api/projects/:id/branches`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `candidates` | 文字の並び | 必ず |

### `project.branch-diff.read`

今のブランチで足した、変えた、消した関数。段は `read`。使うパーツ: `slice-graph-diff`

今の口: `GET /api/projects/:id/branch-diff`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `base` | 文字、200 文字まで | 任意 | `{$props.base}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `anchors.added` | 文字の並び | 必ず |
| `anchors.changed` | 文字の並び | 必ず |
| `available` | 真偽 | 必ず |
| `base` | 文字 | 無い時がある |
| `reason` | 文字 | 無い時がある |
| `summary.functionsAdded` | 整数 | 必ず |
| `summary.functionsChanged` | 整数 | 必ず |
| `summary.functionsRemoved` | 整数 | 必ず |

比べられない時は、断らずに `available` を偽にして、`reason` に英語の訳を入れる。読むたびに git を動かす。

## 行う

### `project.view.prepare`

画面で見る物を、今のコードから作り直す。段は `write`。使うパーツ: `view-status`

今の口: `POST /api/projects/:id/prepare-web-cache`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

順番待ちに入れて 202 を返す。シーンの記録が無いか古いと、仕事は途中で失敗する (`native/src/web_cache/prepare.cpp`)。先に `scene.graph.sync` が要る。

## 移る先

`#branch-diff`、`#graph`、`#graph-group`、`#project`
