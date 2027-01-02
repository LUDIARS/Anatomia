# プログラムのドメインの中身 (`program-domain`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#program-domain`

受け取る値 (`#program-domain?名前=値`): `project`、`id`、`layer`

必須パーツ:

- `program-domain-detail`: まとまりの良さと、ビジネスとのつながりを確かめます。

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

### `view.program-domain.read`

プログラムのドメインを層ごとに、依存と直す案と一緒に。段は `read`。使うパーツ: `program-domain-detail`

今の口: `GET /api/projects/:id/program-domain-view`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `layers[].domains[].businessDomains[].businessDomainId` | 文字 | 必ず |
| `layers[].domains[].businessDomains[].evidence.codeSymbols[].file` | 文字 | 必ず |
| `layers[].domains[].businessDomains[].evidence.codeSymbols[].id` | 文字 | 必ず |
| `layers[].domains[].businessDomains[].evidence.codeSymbols[].line` | 整数 (空あり) | 必ず |
| `layers[].domains[].businessDomains[].evidence.specClauses[].file` | 文字 | 必ず |
| `layers[].domains[].businessDomains[].evidence.specClauses[].id` | 文字 | 必ず |
| `layers[].domains[].businessDomains[].evidence.specClauses[].line` | 整数 (空あり) | 必ず |
| `layers[].domains[].businessDomains[].weight` | 整数 | 必ず |
| `layers[].domains[].cohesion` | 数 (空あり) | 必ず |
| `layers[].domains[].id` | 文字 | 必ず |
| `layers[].domains[].misfitCount` | 整数 | 必ず |
| `layers[].domains[].modularity` | 数 | 必ず |
| `layers[].domains[].moduleDependencies[].fromModuleId` | 文字 | 必ず |
| `layers[].domains[].moduleDependencies[].group` | 形の決まらない値 | 無い時がある |
| `layers[].domains[].moduleDependencies[].toModuleId` | 文字 | 必ず |
| `layers[].domains[].moduleDependencies[].weight` | 整数 | 必ず |
| `layers[].domains[].modules[].cohesion` | 数 (空あり) | 必ず |
| `layers[].domains[].modules[].misfitCount` | 整数 | 必ず |
| `layers[].domains[].modules[].moduleId` | 文字 | 必ず |
| `layers[].domains[].unlinkedCodeSymbolCount` | 整数 | 必ず |
| `layers[].domains[].unlinkedCodeSymbols[].file` | 文字 | 必ず |
| `layers[].domains[].unlinkedCodeSymbols[].id` | 文字 | 必ず |
| `layers[].domains[].unlinkedCodeSymbols[].line` | 整数 (空あり) | 必ず |
| `layers[].layer` | 文字 | 必ず |

1 件も無い時: 「この層は、今の中身にありません。」、「このドメインは、今の中身にありません。」、「まとまりはありません。」、「中での依存はありません。」、「つながるビジネスのドメインがありません。」、「関数はありません。」、「仕様はありません。」、「ありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

`proposals` の行は 1 から、`classDiagram` の行は 0 から数える。出したタスクの印は、作り直すまで付かない。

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

`#business-domain`、`#program-domains`、`#project`
