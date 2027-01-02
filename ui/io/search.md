# 言葉で探す (`search`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#search`

受け取る値 (`#search?名前=値`): `project`

必須パーツ:

- `corpus-search`: 名前を知らなくても、コードと仕様を見つけます。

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

### `corpus.search`

ふだんの言葉で、コードと仕様を探す。段は `write`。使うパーツ: `corpus-search`

今の口: `POST /api/projects/:id/web/search`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `query` | 文字 | 必須 | 入力欄「探したい事」 |
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `intent` | 文字 | 必ず |
| `query` | 文字 | 必ず |
| `results[].domains` | 文字の並び | 無い時がある |
| `results[].file` | 文字 (空あり) | 無い時がある |
| `results[].kind` | `function` `domain` `module` `spec` | 必ず |
| `results[].line` | 整数 (空あり) | 無い時がある |
| `results[].module` | 文字 (空あり) | 無い時がある |
| `results[].reason` | 文字 | 必ず |
| `results[].ref` | 文字 | 必ず |
| `results[].title` | 文字 | 必ず |

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `search requires a real LLM. LUDIARS runs the claude CLI (claude -p, no API key) — ensure `claude` is on PATH, or set ANATOMIA_LLM_BACKEND to a non-stub backend. The offline stub does not support search (no substring fallback).`: AI を使えません。サーバの PC で、AI の道具が動くかを確かめてください。
- `body must be JSON { query }`: 送った中身の形が違います。画面を読み直してください。
- `missing query (non-empty string)`: 探したい事を入れてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

何も書かない。AI を 2 回呼ぶので、読み直しのたびに動かないよう、行う操作にした。AI の答えが使えない時は、言葉の一致だけで返し、`reason` が `keyword match` になる。行の番号は 0 から数えた物が返る。

## 移る先

`#code-domain`、`#project`
