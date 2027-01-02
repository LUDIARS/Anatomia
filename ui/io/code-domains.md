# コードのドメイン (`code-domains`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

コードから見つけた分け方です。

開く所: `#code-domains`

受け取る値 (`#code-domains?名前=値`): `project`

必須パーツ:

- `code-domain-list`: 決まりに合わない所のあるドメインを見つけます。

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

### `view.domains.read`

コードから見つけたドメインと、決まりに合うか。段は `read`。使うパーツ: `code-domain-list`

今の口: `GET /api/projects/:id/web/domains`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `data[].conforms` | 真偽 | 必ず |
| `data[].domain` | 文字 | 必ず |
| `data[].implementorCount` | 整数 | 必ず |
| `data[].violationCount` | 整数 | 必ず |

1 件も無い時: 「ドメインが見つからないか、絞り込みに当たる物がありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

### `view.domain.read`

ドメインごとの、根拠の仕様と、機能のまとまり。段は `read`。使うパーツ: `misfit-list`

今の口: `GET /api/projects/:id/web/domain-view`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `data.misfits[].anchor` | 文字 | 必ず |
| `data.misfits[].attractedTies` | 整数 | 必ず |
| `data.misfits[].attractedTo` | 文字 | 必ず |
| `data.misfits[].homeModule` | 文字 | 必ず |
| `data.misfits[].homeTies` | 整数 | 必ず |
| `data.misfits[].name` | 文字 | 必ず |

1 件も無い時: 「ありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

まとまりと図は、ドメインの名前を名前にした組で返る。

### `view.access-patterns.read`

1 つだけの物や通信など、あちこちから使われる物。段は `read`。使うパーツ: `access-list`

今の口: `GET /api/projects/:id/web/access-patterns`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `data[].accessors[].access` | 文字 | 必ず |
| `data[].accessors[].domain` | 文字 | 必ず |
| `data[].file` | 文字 | 必ず |
| `data[].group` | 形の決まらない値 | 無い時がある |
| `data[].kind` | `singleton` `service-locator` `facade` `network` | 必ず |
| `data[].name` | 文字 | 必ず |
| `data[].reason` | 文字 | 必ず |
| `data[].target` | 文字 | 無い時がある |

1 件も無い時: 「見つかっていません。」、「どのドメインも使っていません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

### `project.screens.read`

コードから見つけた画面と、属するドメイン。段は `read`。使うパーツ: `code-screen-list`

今の口: `GET /api/projects/:id/screens`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `screens[].domains` | 文字の並び | 必ず |
| `screens[].file` | 文字 | 必ず |
| `screens[].group` | 形の決まらない値 | 無い時がある |
| `screens[].kind` | `page` `view` `panel` `dialog` `menu` `hud` `scene` | 必ず |
| `screens[].name` | 文字 | 必ず |
| `screens[].route` | 文字 | 無い時がある |
| `screens[].stack` | `web` `unity` `native` | 必ず |

1 件も無い時: 「画面は見つかっていません。」

同じ名前の画面が、別のファイルにある事がある。見分ける ID は無い。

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

`#code-domain`、`#project`、`#spec-links`
