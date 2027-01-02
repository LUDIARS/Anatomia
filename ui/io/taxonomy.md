# 前の形の分け方 (`taxonomy`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#taxonomy`

受け取る値 (`#taxonomy?名前=値`): `project`

必須パーツ:

- `taxonomy-view`: 前に決めた分け方を、今の分け方と比べます。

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

### `adjust.model.read`

前の形のドメインとモジュールの分け方。段は `read`。使うパーツ: `taxonomy-view`

今の口: `GET /api/projects/:id/adjust/model`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `taxonomy.domains[].description` | 文字 | 無い時がある |
| `taxonomy.domains[].modules[].description` | 文字 | 無い時がある |
| `taxonomy.domains[].modules[].name` | 文字 | 無い時がある |
| `taxonomy.domains[].modules[].names` | 文字の並び | 無い時がある |
| `taxonomy.domains[].modules[].paths` | 文字の並び | 無い時がある |
| `taxonomy.domains[].name` | 文字 | 必ず |

1 件も無い時: 「前の形の分け方はありません。」、「まとまりはありません。」

断り:

- `adjustment requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

読むだけの口。書く口 (`/adjust/domain` `module` `scene` `retune`) は廃止され、いつも 410 を返す。

## 移る先

`#organization`、`#project`
