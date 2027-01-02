# プロジェクトの入口 (`project`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

1 つのプロジェクトの大きさを見て、見たい所へ進みます。

開く所: `#project`

受け取る値 (`#project?名前=値`): `project`

必須パーツ:

- `project-summary`: 解析がうまくいっているかを、大きさと知らせで確かめます。
- `view-status`: 見ている中身が、今のコードに合っているかを確かめます。
- `project-actions`: コードを直した後に、中身を新しくします。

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

### `project.summary.read`

プロジェクトの大きさと、ドメインの見つかり方の知らせ。段は `read`。使うパーツ: `project-summary`

今の口: `GET /api/projects/:id/summary`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `domains` | 整数 | 必ず |
| `edges` | 整数 | 必ず |
| `files` | 整数 | 必ず |
| `functions` | 整数 | 必ず |
| `links` | 整数 | 必ず |
| `nodes` | 整数 | 必ず |
| `warnings` | 並び | 無い時がある |
| `warnings[].code` | `domain-count-zero` `domain-count-low-vs-taxonomy` | 無い時がある |
| `warnings[].details.functionCount` | 整数 | 無い時がある |
| `warnings[].details.threshold` | 数 | 無い時がある |

前の解析の控えですぐ答え、裏で新しくする。失敗は、訳に関わらず全部「その ID は無い」になる。

### `view.manifest.read`

見る用意ができているか。段は `read`。使うパーツ: `project-actions`、`view-status`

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

## 行う

### `project.view.prepare`

画面で見る物を、今のコードから作り直す。段は `write`。使うパーツ: `project-actions`、`view-status`

今の口: `POST /api/projects/:id/prepare-web-cache`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

順番待ちに入れて 202 を返す。シーンの記録が無いか古いと、仕事は途中で失敗する (`native/src/web_cache/prepare.cpp`)。先に `scene.graph.sync` が要る。

### `project.analysis.run`

プロジェクトの解析をやり直す。段は `write`。使うパーツ: `project-actions`

今の口: `POST /api/projects/:id/analyze`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

順番待ちに入れて 202 を返す。同じプロジェクトの待っている仕事があれば、それを返す。解析の後に、説明の文を AI で作る。

## 移る先

`#branch-diff`、`#business-domains`、`#classes`、`#code-domains`、`#domain-drafts`、`#entrypoints`、`#graph`、`#hotspots`、`#jobs`、`#organization`、`#orphans`、`#program-domains`、`#project-settings`、`#projects`、`#refactoring`、`#scene-knowledge`、`#scene-list`、`#search`、`#spec-links`、`#taxonomy`、`#test-suggestions`
