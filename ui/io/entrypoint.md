# 入口から届く所 (`entrypoint`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#entrypoint`

受け取る値 (`#entrypoint?名前=値`): `project`、`id`

必須パーツ:

- `entry-detail`: この入口から何が動き、どこで途切れるかを見ます。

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

### `view.entrypoint.one`

入口 1 つと、そこから届く関数。段は `read`。使うパーツ: `entry-detail`

今の口: `GET /api/projects/:id/entrypoint-graph/:entryId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `entryId` | 文字、200 文字まで | 必須 | `{$props.id}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `edges` | 並び | 必ず |
| `entry.activatesDomains.business` | 文字の並び | 必ず |
| `entry.activatesDomains.program` | 文字の並び | 必ず |
| `entry.classes` | 文字の並び | 必ず |
| `entry.detector` | 文字の並び | 必ず |
| `entry.frontierCount` | 整数 | 必ず |
| `entry.id` | 文字 | 必ず |
| `entry.maxDistance` | 整数 | 必ず |
| `entry.phase` | 文字 | 無い時がある |
| `entry.reached` | 整数 | 必ず |
| `entry.sceneIds` | 文字の並び | 必ず |
| `entry.symbol.line` | 整数 | 必ず |
| `entry.symbol.name` | 文字 | 必ず |
| `entry.symbol.path` | 文字 | 必ず |
| `nodes` | 並び | 必ず |
| `nodes[].anchor` | 文字 | 必ず |
| `nodes[].frontier` | 並び | 必ず |
| `nodes[].frontier[].calleeName` | 文字 | 必ず |
| `nodes[].frontier[].reason` | `abstract-no-impl` `external-type` `unresolved-receiver` `no-local-candidate` | 必ず |
| `nodes[].name` | 文字 | 必ず |
| `nodes[].owner` | 文字 | 無い時がある |
| `nodes[].path` | 文字 | 必ず |
| `nodes[].programDomain` | 文字 | 無い時がある |

1 件も無い時: 「届く関数がないか、絞り込みに当たる物がありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

今の画面は全部を読んでから 1 つを選び分けている。`distance` は入口の ID を名前にした組なので、宣言からは引けず、段の数は図の部品だけが使う。行の番号は 0 から数えた物が返る。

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

`#business-domain`、`#entrypoints`、`#project`、`#scene`
