# プロジェクトの設定 (`project-settings`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#project-settings`。Anatomia 自身の画面でだけ開ける

受け取る値 (`#project-settings?名前=値`): `project`

必須パーツ:

- `spec-dirs`: 仕様とコードがつながるように、仕様の文書の場所を決めます。

## 読む

### `project.list.read`

登録したプロジェクトの一覧。段は `read`。使うパーツ: `project-name`、`project-remove`

今の口: `GET /api/projects`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects[].id` | 文字 | 必ず |
| `projects[].name` | 文字 | 必ず |
| `projects[].rootPath` | 文字 | 必ず |

1 件も無い時: 「このプロジェクトは登録されていません。一覧から選び直してください。」

`selected` は、コマンドや AI の道具が相手を省いた時に使うプロジェクト。画面から選び直す口は無い。

### `project.spec-config.read`

仕様の文書を読む場所。段は `read`。使うパーツ: `spec-dirs`

今の口: `GET /api/projects/:id/spec-config`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `dirs` | 文字の並び | 無い時がある |
| `source` | `configured` `auto` `root` `missing` | 必ず |

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

決めた場所が無い時は近くの場所を探し、見つけた物を登録に書く。

## 行う

### `project.spec-dirs.write`

仕様の文書を読む場所を決める。段は `write`。使うパーツ: `spec-dirs`

**Anatomia (C++) に、まだ口が無い。** 今の口 (`PUT /api/projects/:id/spec-config`) は場所を並びで受ける。入力欄は並びを作れないので、1 行に 1 つ書いた文で受ける形が要る。今は画面が行で分けて送っている。 想定する口: `PUT /api/projects/:id/spec-dirs`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `dirs` | 文字、4000 文字まで | 必須 | 入力欄「フォルダ」 |
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

### `project.spec-config.write`

仕様の文書を読む場所を、自動で探す形に戻す。段は `write`。行う前に確かめる。使うパーツ: `spec-dirs`

今の口: `PUT /api/projects/:id/spec-config`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `specDirs` | 文字の並び (空あり) | 必須 | `null` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `invalid JSON body`: 送った中身の形が違います。画面を読み直してください。
- `specDirs or knowledgeWriteRoot is required`: 送った中身の形が違います。画面を読み直してください。
- `specDirs must be an array of dirs, or null to clear`: 送った中身の形が違います。画面を読み直してください。
- `specDirs entries must be non-empty strings`: 空の行があります。フォルダを 1 行に 1 つ書いてください。
- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

`null` を送ると決めた場所を消す。場所の並びも受けるが、入力欄は並びを作れないので、決める方は `project.spec-dirs.write` に分けた。無いフォルダの断りには、その場所が入る。

### `project.unregister`

プロジェクトの登録を外す。元のファイルは消えない。段は `human`。行う前に確かめる。使うパーツ: `project-remove`

今の口: `DELETE /api/projects/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

登録と、その解析の控えを消す (`native/src/project/manager.cpp` の remove_project)。無い ID の断りには ID が入るので、言い換え表に書けない。

## 移る先

`#project`、`#projects`
