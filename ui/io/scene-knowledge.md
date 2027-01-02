# シーンの記録 (`scene-knowledge`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

画面用のデータを作る前に、ここが新しくなっている必要があります。

開く所: `#scene-knowledge`

受け取る値 (`#scene-knowledge?名前=値`): `project`

必須パーツ:

- `scene-sync`: 記録が古いと画面用のデータが作れないので、今のコードに合わせます。
- `scene-record-list`: シーンの元になったコードを確かめます。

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

### `scene.graph.read`

コードから導いて記録したシーン。段は `read`。使うパーツ: `scene-record-list`、`scene-sync`

今の口: `GET /api/projects/:id/scenes`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `knowledgeHead` | 文字 (空あり) | 無い時がある |
| `manifest.knowledgeHead` | 文字 | 無い時がある |
| `scenes` | 並び | 必ず |
| `scenes[].activeDomainIds` | 文字の並び | 必ず |
| `scenes[].annotation.label` | 文字 | 無い時がある |
| `scenes[].elements` | 並び | 必ず |
| `scenes[].id` | 文字 | 必ず |
| `scenes[].kind` | 文字 | 必ず |
| `scenes[].label` | 文字 | 必ず |
| `scenes[].origin` | `static-code` `engine-asset` `route` `workflow` | 必ず |
| `scenes[].sourceAnchor.path` | 文字 | 必ず |
| `scenes[].tombstone` | 真偽 | 必ず |
| `scenes[].transitionSceneIds` | 文字の並び | 必ず |
| `stale` | 真偽 | 必ず |
| `staleReasons` | 文字の並び | 必ず |

1 件も無い時: 「記録したシーンがないか、絞り込みに当たる物がありません。」

1 度も同期していない時は `manifest` が空で、`knowledgeHead` が付く。

## 行う

### `scene.graph.sync`

今のコードからシーンを導き直し、記録する。段は `write`。行う前に確かめる。使うパーツ: `scene-sync`

今の口: `POST /api/projects/:id/scenes/sync`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `confirmSync` | 真偽 | 必須 | `true` |
| `expectedHead` | 文字 (空あり) | 必須 | `{$reads.s.manifest.knowledgeHead??$reads.s.knowledgeHead}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canonicalChanged` | 真偽 | 必ず |
| `projectionError` | 文字 (空あり) | 必ず |

断り:

- `scene sync requires expectedHead`: 記録の版が分かりません。画面を読み直してください。
- `scene sync requires confirmSync=true`: 確かめの返事が届いていません。もう一度押してください。
- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

消せない記録に足す。中身はコードから導くので、コードを直して同期し直せば戻る。版が合わない時の断りは、英語の文に版の番号が入るので、言い換え表に書けない。

## 移る先

`#project`、`#scene-list`、`#scene-record`
