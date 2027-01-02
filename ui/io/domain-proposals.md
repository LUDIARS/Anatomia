# 仕様からドメインの案を作る (規則で) (`domain-proposals`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#domain-proposals`。Anatomia 自身の画面でだけ開ける

受け取る値 (`#domain-proposals?名前=値`): `project`

必須パーツ:

- `domain-proposals`: 仕様にあるのに決まっていないドメインを、確定します。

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

## 行う

### `domain.organization.propose-spec`

仕様の見出しから、ドメインの案を作る。段は `write`。使うパーツ: `domain-proposals`

今の口: `POST /api/projects/:id/domain-organization/proposals/spec`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `expectedHead` | 文字 (空あり) | 必ず |
| `proposals` | 並び | 必ず |
| `proposals[].assignable` | 真偽 | 必ず |
| `proposals[].assumptions` | 文字の並び | 必ず |
| `proposals[].boundary.inScope` | 文字の並び | 必ず |
| `proposals[].boundary.outOfScope` | 文字の並び | 必ず |
| `proposals[].candidateId` | 文字 | 必ず |
| `proposals[].evidence.deterministic[].clauseId` | 文字 | 必ず |
| `proposals[].evidence.deterministic[].reason` | 文字 | 必ず |
| `proposals[].name` | 文字 | 必ず |
| `proposals[].proposalId` | 文字 | 必ず |
| `proposals[].purpose` | 文字 | 必ず |
| `proposals[].responsibilities` | 文字の並び | 必ず |
| `proposals[].sourceClauseIds` | 文字の並び | 必ず |
| `proposals[].unresolvedQuestions` | 文字の並び | 必ず |

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

何も書かない。決まった規則で作り、AI は使わない。

### `organization.domain.approve-one`

ドメインの案を 1 つ、直した中身で確定する。段は `human`。行う前に確かめる。使うパーツ: `domain-proposals`

**Anatomia (C++) に、まだ口が無い。** 今の口 (`gate-a`) は、案の全部を、直した後の並びと親子の並びで 1 度に受ける。入力欄は並びを作れないので、案の番号と、直した欄だけを受ける形が要る。 想定する口: `POST /api/projects/:id/domain-organization/proposals/approve-one`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `purpose` | 文字、4000 文字まで | 必須 | 入力欄「目的」 |
| `parentCandidateId` | 文字、400 文字まで | 任意 | 入力欄「親にするドメイン」 |
| `assignable` | 真偽 | 任意 | 入力欄「関数を入れてよい」 |
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `proposalId` | 文字 | 必須 | `{proposalId}` |
| `expectedHead` | 文字 (空あり) | 必須 | `{$result.expectedHead}` |
| `reviewRef` | 文字 | 必須 | `web:domain-organization` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

### `organization.domain.approve`

ドメインの案の全部を、作ったままで確定する。段は `human`。行う前に確かめる。使うパーツ: `domain-proposals`

今の口: `POST /api/projects/:id/domain-organization/gate-a`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `confirmApply` | 真偽 | 必須 | `true` |
| `proposals` | 並び | 必須 | `{$result.proposals}` |
| `hierarchy` | 並び | 必須 | `[]` |
| `expectedHead` | 文字 (空あり) | 必須 | `{$result.expectedHead}` |
| `reviewRef` | 文字 | 必須 | `web:domain-organization` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `writtenDomainFiles` | 文字の並び | 必ず |

断り:

- `Gate A requires confirmApply=true`: 確かめの返事が届いていません。もう一度押してください。
- `Gate A requires at least one proposal`: 確定する案がありません。
- `project management requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

消せない記録に足し、ドメインの文書をプロジェクトに書く。版が合わない時の断りは、英語の文に版の番号が入るので、言い換え表に書けない。

## 移る先

`#domain-drafts`、`#organization`、`#project`
