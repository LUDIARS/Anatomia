# プロジェクト (`projects`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

解析の相手にしている、コードのフォルダです。

開く所: `#projects`、メニューにある

必須パーツ:

- `project-list`: どのプロジェクトを見るかを選びます。
- `project-add`: 新しいプロジェクトを、解析の相手に加えます。

## 読む

### `project.list.read`

登録したプロジェクトの一覧。段は `read`。使うパーツ: `project-list`

今の口: `GET /api/projects`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects[].addedAt` | 文字 | 必ず |
| `projects[].id` | 文字 | 必ず |
| `projects[].name` | 文字 | 必ず |
| `projects[].rootPath` | 文字 | 必ず |
| `selected` | 文字 (空あり) | 必ず |

1 件も無い時: 「まだプロジェクトがありません。下の欄から登録してください。」

`selected` は、コマンドや AI の道具が相手を省いた時に使うプロジェクト。画面から選び直す口は無い。

### `project.states.read`

登録したプロジェクトの全部の、大きさと見る用意の様子。段は `read`。使うパーツ: `project-states`

**Anatomia (C++) に、まだ口が無い。** 今の画面は、プロジェクト 1 つごとに件数 (`/summary`) と用意の様子 (`/web/manifest`) を読みに行く。一覧の 1 件ごとには読めないので、まとめて返す口が要る。 想定する口: `GET /api/project-states`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects[].domains` | 整数 (空あり) | 必ず |
| `projects[].files` | 整数 (空あり) | 必ず |
| `projects[].functions` | 整数 (空あり) | 必ず |
| `projects[].id` | 文字 | 必ず |
| `projects[].name` | 文字 | 必ず |
| `projects[].nodes` | 整数 (空あり) | 必ず |
| `projects[].view` | `ready` `stale` `missing` | 必ず |
| `projects[].warning` | 文字 (空あり) | 必ず |

1 件も無い時: 「プロジェクトがありません。」

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

## 行う

### `project.register`

プロジェクトを登録し、そのまま解析する。段は `write`。使うパーツ: `project-add`

今の口: `POST /api/projects`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字 | 必須 | 入力欄「名前」 |
| `rootPath` | 文字 | 必須 | 入力欄「フォルダ」 |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `analyzed.files` | 整数 | 必ず |
| `analyzed.functions` | 整数 | 必ず |

断り:

- `invalid JSON body`: 送った中身の形が違います。画面を読み直してください。
- `name and rootPath are required`: 名前とフォルダの両方を入れてください。
- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

解析が終わるまで答えない。フォルダが無いなど、登録の途中の失敗は、語の無い 500 になる。`knowledgeWriteRoot` (ドメインの記録を書く所) も受けるが、今の画面は送らない。

## 移る先

`#project`
