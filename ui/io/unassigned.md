# 関数をドメインに入れる (`unassigned`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#unassigned`。Anatomia 自身の画面でだけ開ける

受け取る値 (`#unassigned?名前=値`): `project`

必須パーツ:

- `unassigned-list`: ドメインの決まっていない関数を、正しい所に入れます。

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

### `domain.map.read`

ドメインの記録、その結び付き、まだ割り当てていないコード。段は `read`。使うパーツ: `unassigned-list`

今の口: `GET /api/projects/:id/domain-organization`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `domains` | 並び | 必ず |
| `domains[].id` | 文字 | 必ず |
| `domains[].name` | 文字 | 必ず |
| `unassignedCodeSymbols` | 並び | 必ず |
| `unassignedCodeSymbols[].anchorId` | 文字 (空あり) | 必ず |
| `unassignedCodeSymbols[].id` | 文字 | 必ず |
| `unassignedCodeSymbols[].qualifiedName` | 文字 | 必ず |
| `unassignedCodeSymbols[].sourcePath` | 文字 | 必ず |
| `unassignedCodeSymbols[].sourceRange.startLine` | 整数 | 無い時がある |

1 件も無い時: 「入れていない関数がないか、絞り込みに当たる物がありません。」

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

件数の上限が無く、数千件を一度に返す事がある。行の番号は 0 から数えた物が返る。

## 行う

### `domain.organization.propose-assignment`

関数 1 つを、選んだドメインに入れる案を作る。段は `write`。使うパーツ: `unassigned-list`

今の口: `POST /api/projects/:id/domain-organization/proposals/assignment`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `domainId` | 文字、400 文字まで | 必須 | 入力欄「入れるドメイン」 |
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `anchorId` | 文字、200 文字まで | 必須 | `{anchorId}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `action` | 組 | 必ず |
| `action.action` | `assign-existing` `move` `unassign` `abstain` | 必ず |
| `action.afterOwner` | 文字 (空あり) | 必ず |
| `action.beforeOwner` | 文字 (空あり) | 必ず |
| `action.confidence` | 数 | 必ず |
| `action.negativeEvidence` | 並び | 必ず |
| `action.negativeEvidence[].confidence` | 数 | 必ず |
| `action.negativeEvidence[].detail` | 文字 | 必ず |
| `action.negativeEvidence[].kind` | `explicit-annotation` `ratified-spec-link` `signature` `call-neighborhood` `path-pattern` `name-pattern` `negative-boundary` | 必ず |
| `action.positiveEvidence` | 並び | 必ず |
| `action.positiveEvidence[].confidence` | 数 | 必ず |
| `action.positiveEvidence[].detail` | 文字 | 必ず |
| `action.positiveEvidence[].kind` | `explicit-annotation` `ratified-spec-link` `signature` `call-neighborhood` `path-pattern` `name-pattern` `negative-boundary` | 必ず |
| `action.rationale` | 文字 | 必ず |
| `action.symbol.qualifiedName` | 文字 | 必ず |
| `action.symbol.sourcePath` | 文字 | 必ず |
| `action.symbol.startLine` | 整数 | 必ず |
| `codeRevision` | 文字 | 必ず |
| `expectedHead` | 文字 (空あり) | 必ず |

断り:

- `anchorId and domainId are required`: 入れるドメインを選んでください。
- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

何も書かない。

### `domain.change.apply-assignment`

関数をドメインに入れる案を確定する。段は `human`。行う前に確かめる。使うパーツ: `unassigned-list`

今の口: `POST /api/projects/:id/domain-organization/gate-b`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `confirmApply` | 真偽 | 必須 | `true` |
| `actions` | 並び | 必須 | `["{$result.action}"]` |
| `expectedHead` | 文字 (空あり) | 必須 | `{$result.expectedHead}` |
| `codeRevision` | 文字 | 必須 | `{$result.codeRevision}` |
| `reviewRef` | 文字 | 必須 | `web:domain-organization` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `residual.clauses` | 整数 | 必ず |
| `residual.codeSymbols` | 整数 | 必ず |

断り:

- `Gate B requires confirmApply=true`: 確かめの返事が届いていません。もう一度押してください。
- `Gate B requires at least one assignment action`: 確定する案がありません。
- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

消せない記録に足す。確定の後の解析に失敗すると、確定が済んでいても断りが返る。版が合わない時の断りは、英語の文に版の番号が入るので、言い換え表に書けない。

## 移る先

`#organization`、`#project`
