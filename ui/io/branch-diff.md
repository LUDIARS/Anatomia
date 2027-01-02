# ブランチの変更 (`branch-diff`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#branch-diff`

受け取る値 (`#branch-diff?名前=値`): `project`

必須パーツ:

- `branch-diff`: 今のブランチで、どの関数を変えたかを確かめます。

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

### `project.branch.list`

比べる元に選べるブランチ。段は `read`。使うパーツ: `branch-diff`

今の口: `GET /api/projects/:id/branches`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `autoBase` | 文字 (空あり) | 必ず |
| `candidates` | 文字の並び | 必ず |
| `current` | 文字 (空あり) | 必ず |

### `project.branch-diff.read`

今のブランチで足した、変えた、消した関数。段は `read`。使うパーツ: `branch-diff`

今の口: `GET /api/projects/:id/branch-diff`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `base` | 文字、200 文字まで | 任意 | `{$state.base}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `available` | 真偽 | 必ず |
| `files[].added` | 並び | 必ず |
| `files[].added[].line` | 整数 | 必ず |
| `files[].added[].name` | 文字 | 必ず |
| `files[].changed` | 並び | 必ず |
| `files[].changed[].line` | 整数 | 必ず |
| `files[].changed[].name` | 文字 | 必ず |
| `files[].path` | 文字 | 必ず |
| `files[].removed` | 並び | 必ず |
| `files[].removed[].line` | 整数 | 必ず |
| `files[].removed[].name` | 文字 | 必ず |
| `files[].status` | `added` `deleted` `modified` | 必ず |
| `reason` | 文字 | 無い時がある |
| `summary.filesChanged` | 整数 | 必ず |
| `summary.functionsAdded` | 整数 | 必ず |
| `summary.functionsChanged` | 整数 | 必ず |
| `summary.functionsRemoved` | 整数 | 必ず |

1 件も無い時: 「変わったファイルはありません。」

比べられない時は、断らずに `available` を偽にして、`reason` に英語の訳を入れる。読むたびに git を動かす。

## 移る先

`#graph`、`#project`
