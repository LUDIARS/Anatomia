# ビジネスのドメイン (`business-domains`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

仕様の側から見た分け方です。

開く所: `#business-domains`

受け取る値 (`#business-domains?名前=値`): `project`

必須パーツ:

- `business-domain-list`: 仕様にある事が、作ってあるかを見ます。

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

### `view.business-domain.read`

ビジネスのドメイン、根拠の仕様、つながるプログラム。段は `read`。使うパーツ: `business-domain-list`、`unlinked-programs`

今の口: `GET /api/projects/:id/business-domain-view`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `domains[].id` | 文字 | 必ず |
| `domains[].name` | 文字 | 必ず |
| `domains[].parentId` | 文字 (空あり) | 必ず |
| `domains[].programDomains` | 並び | 必ず |
| `domains[].purpose` | 文字 | 必ず |
| `domains[].specRefs` | 並び | 必ず |
| `domains[].status` | `implemented` `spec-only` `missing` | 必ず |
| `unlinkedProgramDomains[].codeSymbolCount` | 整数 | 必ず |
| `unlinkedProgramDomains[].codeSymbols[].file` | 文字 | 必ず |
| `unlinkedProgramDomains[].codeSymbols[].id` | 文字 | 必ず |
| `unlinkedProgramDomains[].codeSymbols[].line` | 整数 (空あり) | 必ず |
| `unlinkedProgramDomains[].programDomainId` | 文字 | 必ず |

1 件も無い時: 「確定したビジネスのドメインがないか、絞り込みに当たる物がありません。」、「全部つながっています。」、「関数はありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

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

`#business-domain`、`#organization`、`#program-domains`、`#project`
