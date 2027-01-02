# ビジネスのドメインの中身 (`business-domain`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#business-domain`

受け取る値 (`#business-domain?名前=値`): `project`、`id`

必須パーツ:

- `business-domain-detail`: 目的と範囲、根拠の仕様、つながるプログラムを確かめます。

## 読む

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

ビジネスのドメイン、根拠の仕様、つながるプログラム。段は `read`。使うパーツ: `business-domain-detail`

今の口: `GET /api/projects/:id/business-domain-view`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `domains[].boundary.inScope` | 文字の並び | 必ず |
| `domains[].boundary.outOfScope` | 文字の並び | 必ず |
| `domains[].childIds` | 文字の並び | 必ず |
| `domains[].id` | 文字 | 必ず |
| `domains[].name` | 文字 | 必ず |
| `domains[].parentId` | 文字 (空あり) | 必ず |
| `domains[].programDomains[].codeSymbols[].file` | 文字 | 必ず |
| `domains[].programDomains[].codeSymbols[].id` | 文字 | 必ず |
| `domains[].programDomains[].codeSymbols[].line` | 整数 (空あり) | 必ず |
| `domains[].programDomains[].programDomainId` | 文字 | 必ず |
| `domains[].programDomains[].weight` | 整数 | 必ず |
| `domains[].purpose` | 文字 | 必ず |
| `domains[].relatedDomainIds` | 文字の並び | 必ず |
| `domains[].relatedSceneIds` | 文字の並び | 必ず |
| `domains[].specRefs[].excerpt` | 文字 | 必ず |
| `domains[].specRefs[].file` | 文字 | 必ず |
| `domains[].specRefs[].heading` | 文字 | 必ず |
| `domains[].specRefs[].id` | 文字 | 必ず |
| `domains[].specRefs[].line` | 整数 (空あり) | 必ず |
| `domains[].status` | `implemented` `spec-only` `missing` | 必ず |

1 件も無い時: 「このドメインは、今の中身にありません。」、「根拠の仕様がありません。」、「つながるプログラムのドメインがありません。」、「間に入る関数はありません。」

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

`#business-domain`、`#business-domains`、`#organization`、`#program-domains`、`#project`、`#scene`
