# 入口 (`entrypoints`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

プログラムが動き始める所です。

開く所: `#entrypoints`

受け取る値 (`#entrypoints?名前=値`): `project`

必須パーツ:

- `entry-list`: どこから動き始めるかを見て、1 つ選びます。
- `unrooted-list`: 使われていないかもしれない関数を見つけます。

## 読む

### `project.list.read`

登録したプロジェクトの一覧。段は `read`。使うパーツ: `project-name`

今の口: `GET /api/projects`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects[].id` | 文字 | 必ず |
| `projects[].name` | 文字 | 必ず |
| `projects[].rootPath` | 文字 | 必ず |

1 件も無い時: 「このプロジェクトは登録されていません。一覧から選び直してください。」

`selected` は、コマンドや AI の道具が相手を省いた時に使うプロジェクト。画面から選び直す口は無い。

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

### `view.entrypoint.read`

入口の一覧と、どこからも届かない関数。段は `read`。使うパーツ: `entry-list`、`entry-notes`、`unrooted-list`

今の口: `GET /api/projects/:id/entrypoint-graph`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `diagnostics[].kind` | `max-depth` `no-entry-detected` `config-invalid` | 必ず |
| `diagnostics[].message` | 文字 | 必ず |
| `entries[].classes` | 文字の並び | 必ず |
| `entries[].frontierCount` | 整数 | 必ず |
| `entries[].id` | 文字 | 必ず |
| `entries[].maxDistance` | 整数 | 必ず |
| `entries[].reached` | 整数 | 必ず |
| `entries[].symbol.line` | 整数 | 必ず |
| `entries[].symbol.name` | 文字 | 必ず |
| `entries[].symbol.path` | 文字 | 必ず |
| `unrooted` | 並び | 必ず |
| `unrooted[].anchor` | 文字 | 必ず |
| `unrooted[].name` | 文字 | 必ず |
| `unrooted[].path` | 文字 | 必ず |

1 件も無い時: 「知らせはありません。」、「入口が見つからないか、絞り込みに当たる物がありません。」、「ありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

今の画面は同じ中身を `/web/entrypoint-view` から読む。行の番号は 0 から数えた物が返る。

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

`#entrypoint`、`#project`
