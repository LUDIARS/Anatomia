# クラスのつながり (`classes`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#classes`

受け取る値 (`#classes?名前=値`): `project`

必須パーツ:

- `class-list`: クラスどうしのつながりと、置き場所を見ます。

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

### `view.program-domain.read`

プログラムのドメインを層ごとに、依存と直す案と一緒に。段は `read`。使うパーツ: `class-list`

今の口: `GET /api/projects/:id/program-domain-view`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `classDiagram.edges` | 並び | 必ず |
| `classDiagram.nodes` | 並び | 必ず |
| `classDiagram.nodes[]._meta.coupling` | 整数 | 必ず |
| `classDiagram.nodes[]._meta.domain` | 文字 | 必ず |
| `classDiagram.nodes[]._meta.fanIn` | 整数 | 必ず |
| `classDiagram.nodes[]._meta.fanOut` | 整数 | 必ず |
| `classDiagram.nodes[]._meta.file` | 文字 | 必ず |
| `classDiagram.nodes[]._meta.memberCount` | 整数 | 必ず |
| `classDiagram.nodes[].id` | 文字 | 必ず |
| `classDiagram.nodes[].label` | 文字 | 必ず |

1 件も無い時: 「クラスがないか、絞り込みに当たる物がありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

`proposals` の行は 1 から、`classDiagram` の行は 0 から数える。出したタスクの印は、作り直すまで付かない。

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

`#program-domains`、`#project`
