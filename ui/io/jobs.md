# 仕事 (`jobs`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

頼んだ解析と、画面用のデータ作りの進みです。サーバを起動し直すと消えます。

開く所: `#jobs`、メニューにある

必須パーツ:

- `analyze-job-list`: 解析が終わったか、失敗したかを見ます。
- `prepare-job-list`: 画面の中身が、いつ新しくなるかを見ます。

## 読む

### `project.view.jobs`

見る用意の順番待ちと結果。段は `read`。使うパーツ: `prepare-job-list`

今の口: `GET /api/prepare-jobs`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `jobs[].enqueuedAt` | ISO 8601 の時刻 | 必ず |
| `jobs[].error` | 文字 (空あり) | 必ず |
| `jobs[].finishedAt` | ISO 8601 の時刻 (空あり) | 必ず |
| `jobs[].id` | 文字 | 必ず |
| `jobs[].phase` | `analyzing` `building views` `writing` (空あり) | 必ず |
| `jobs[].projectId` | 文字 | 必ず |
| `jobs[].result` | 組 (空あり) | 必ず |
| `jobs[].result.views` | 整数 | 無い時がある |
| `jobs[].startedAt` | ISO 8601 の時刻 (空あり) | 必ず |
| `jobs[].state` | `queued` `running` `done` `failed` | 必ず |

1 件も無い時: 「サーバを起動してから、データを作る仕事はありません。」

断り:

- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

サーバを起動し直すと消える。失敗の訳は英語の文で返る。

### `project.analysis.jobs`

解析の順番待ちと結果。段は `read`。使うパーツ: `analyze-job-list`

今の口: `GET /api/analyze-jobs`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `jobs[].enqueuedAt` | ISO 8601 の時刻 | 必ず |
| `jobs[].error` | 文字 (空あり) | 必ず |
| `jobs[].finishedAt` | ISO 8601 の時刻 (空あり) | 必ず |
| `jobs[].id` | 文字 | 必ず |
| `jobs[].phase` | `invalidating cache` `analyzing` `prewarming` (空あり) | 必ず |
| `jobs[].projectId` | 文字 | 必ず |
| `jobs[].result` | 組 (空あり) | 必ず |
| `jobs[].result.files` | 整数 | 無い時がある |
| `jobs[].result.functions` | 整数 | 無い時がある |
| `jobs[].startedAt` | ISO 8601 の時刻 (空あり) | 必ず |
| `jobs[].state` | `queued` `running` `done` `failed` | 必ず |

1 件も無い時: 「サーバを起動してから、解析の仕事はありません。」

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

サーバを起動し直すと消える。
