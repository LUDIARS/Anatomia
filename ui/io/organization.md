# ドメインの整理 (`organization`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

確定した記録と、仕様とコードの食い違いを見ます。

開く所: `#organization`

受け取る値 (`#organization?名前=値`): `project`

必須パーツ:

- `domain-map`: 今、何がドメインとして決まっているかを見ます。
- `drift-list`: 仕様とコードの、片方にしか無い物を見つけます。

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

ドメインの記録、その結び付き、まだ割り当てていないコード。段は `read`。使うパーツ: `domain-edges`、`domain-map`、`drift-list`

今の口: `GET /api/projects/:id/domain-organization`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `domains[].assignable` | 真偽 | 必ず |
| `domains[].childIds` | 文字の並び | 必ず |
| `domains[].id` | 文字 | 必ず |
| `domains[].implementationStatus` | `implemented` `missing` | 必ず |
| `domains[].name` | 文字 | 必ず |
| `domains[].ownedClauseIds` | 文字の並び | 必ず |
| `domains[].ownedCodeSymbolIds` | 文字の並び | 必ず |
| `domains[].parentId` | 文字 (空あり) | 必ず |
| `domains[].purpose` | 文字 | 必ず |
| `driftFindings[].disposition` | `none` `gate-a` `gate-b` | 必ず |
| `driftFindings[].entityId` | 文字 | 必ず |
| `driftFindings[].kind` | `spec-only` `code-only` | 必ず |
| `knowledgeHead` | 文字 (空あり) | 必ず |
| `typedEdges[].evidence.confidence` | 数 | 無い時がある |
| `typedEdges[].evidence.rationale` | 文字 | 無い時がある |
| `typedEdges[].from` | 文字 | 必ず |
| `typedEdges[].group` | 形の決まらない値 | 無い時がある |
| `typedEdges[].id` | 文字 | 必ず |
| `typedEdges[].kind` | 文字 | 必ず |
| `typedEdges[].size` | 形の決まらない値 | 無い時がある |
| `typedEdges[].to` | 文字 | 必ず |

1 件も無い時: 「記録したドメインがないか、絞り込みに当たる物がありません。」、「食い違いはありません。」、「結び付きがないか、絞り込みに当たる物がありません。」

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

件数の上限が無く、数千件を一度に返す事がある。行の番号は 0 から数えた物が返る。

## 移る先

`#domain-proposals`、`#project`、`#unassigned`
