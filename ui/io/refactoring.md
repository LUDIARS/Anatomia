# 直した方がよい所 (`refactoring`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#refactoring`。Anatomia 自身の画面でだけ開ける

受け取る値 (`#refactoring?名前=値`): `project`

必須パーツ:

- `refactoring-list`: 直す価値のある所を選び、タスクにします。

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

プログラムのドメインを層ごとに、依存と直す案と一緒に。段は `read`。使うパーツ: `refactoring-list`

今の口: `GET /api/projects/:id/program-domain-view`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `proposals[].action` | `move` `split-module` `break-cycle` `dedupe` `layer-fix` | 必ず |
| `proposals[].evidence.detail` | 文字 | 必ず |
| `proposals[].evidence.metric` | `external-ties` `cohesion` `layer-edge-weight` `cycle-members` `duplicate-copies` | 必ず |
| `proposals[].evidence.threshold` | 数 | 必ず |
| `proposals[].evidence.value` | 数 | 必ず |
| `proposals[].impactRadius.codeSymbols` | 整数 | 必ず |
| `proposals[].impactRadius.domains` | 整数 | 必ず |
| `proposals[].impactRadius.modules` | 整数 | 必ず |
| `proposals[].proposalId` | 文字 | 必ず |
| `proposals[].rule` | `misfit` `low-cohesion` `layer-violation` `cycle` `structural-dup` | 必ず |
| `proposals[].targets[].file` | 文字 | 必ず |
| `proposals[].targets[].line` | 整数 | 必ず |
| `proposals[].targets[].stableId` | 文字 | 必ず |
| `proposals[].task` | 組 | 無い時がある |
| `proposals[].task.id` | 文字 | 無い時がある |
| `proposals[].task.status` | `open` `done` | 無い時がある |

1 件も無い時: 「直す案はありません。」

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

### `refactoring.task.issue`

直す案を、タスクとして外のサービスに出す。段は `human`。行う前に確かめる。使うパーツ: `refactoring-list`

今の口: `POST /api/projects/:id/refactoring-tasks`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `proposalId` | 文字 | 必須 | `{proposalId}` |
| `confirm` | 真偽 | 必須 | `true` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `task.id` | 文字 | 必ず |

断り:

- `human_confirmation_required: confirm must be true`: 確かめの返事が届いていません。もう一度押してください。
- `proposal is not active`: この案は、もうありません。画面用のデータを作り直してください。
- `refactoring task issuance failed`: タスクを出せませんでした。送る先の設定を確かめてください。
- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `unknown project`: このプロジェクトは登録されていません。
- `body must be JSON`: 送った中身の形が違います。画面を読み直してください。
- `proposalId must be a string`: 送った中身の形が違います。画面を読み直してください。
- `refactoring tasks require manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

送る先は、サーバの設定 (`ANATOMIA_REFACTORING_TASK_SINK`) で決まる。設定が無い時も、送れなかった時も、同じ断りになる。

## 移る先

`#program-domains`、`#project`、`#source`
