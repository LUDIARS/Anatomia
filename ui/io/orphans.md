# どこにも入らない関数 (`orphans`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

先に、仕様からドメインを作って確定しておく必要があります。

開く所: `#orphans`。Anatomia 自身の画面でだけ開ける

受け取る値 (`#orphans?名前=値`): `project`

必須パーツ:

- `orphan-list`: ドメインの定義から漏れたコードを見つけます。
- `orphan-draft`: 漏れた群に、仕様とドメインを付けます。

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

### `domain.orphans.read`

確定したドメインの、どこにも入らない関数。段は `read`。使うパーツ: `orphan-draft`、`orphan-list`

今の口: `GET /api/projects/:id/flow/orphans`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `investigation.candidateGroups` | 並び | 必ず |
| `investigation.candidateGroups[].cohesion` | 数 | 必ず |
| `investigation.candidateGroups[].functionCount` | 整数 | 必ず |
| `investigation.candidateGroups[].functions[].anchor` | 文字 | 必ず |
| `investigation.candidateGroups[].functions[].file` | 文字 | 必ず |
| `investigation.candidateGroups[].functions[].line` | 整数 | 必ず |
| `investigation.candidateGroups[].functions[].name` | 文字 | 必ず |
| `investigation.candidateGroups[].groupId` | 文字 | 必ず |
| `investigation.candidateGroups[].label` | 文字 | 必ず |
| `investigation.functions` | 並び | 必ず |
| `investigation.functions[].anchor` | 文字 | 必ず |
| `investigation.functions[].file` | 文字 | 必ず |
| `investigation.functions[].line` | 整数 | 必ず |
| `investigation.functions[].name` | 文字 | 必ず |
| `investigation.functions[].signature` | 文字 | 必ず |
| `investigation.granularity` | `dir` `class` | 必ず |
| `investigation.minGroupFunctions` | 数 | 必ず |
| `investigation.remainingFunctions` | 並び | 必ず |
| `investigation.snapshotId` | 文字 | 必ず |

1 件も無い時: 「案を作るほど大きな群はありません。」、「ありません。」

断り:

- `gate_a_required: approve the spec-derived domain baseline before orphan investigation`: 先に、仕様からドメインを作って確定してください。
- `gate_a_stale: the approved ontology changed; review the baseline and approve Gate A again`: 確定した後に、ドメインの定義が変わりました。もう一度、仕様からドメインを作って確定してください。
- `flow requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

コードが変わった後は、解析を待ってから答える。行は 1 から数える。

## 行う

### `domain.orphan.propose`

大きな群ごとに、ドメインと仕様の下書きを AI で作る。段は `write`。使うパーツ: `orphan-draft`

今の口: `POST /api/projects/:id/flow/orphan-proposals`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `snapshotId` | 文字 | 必須 | `{$reads.o.investigation.snapshotId}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `proposals[].domain.description` | 文字 | 必ず |
| `proposals[].domain.name` | 文字 | 必ず |
| `proposals[].domain.rationale` | 文字 | 必ず |
| `proposals[].evidence` | 並び | 必ず |
| `proposals[].evidence[].anchor` | 文字 | 必ず |
| `proposals[].evidence[].file` | 文字 | 必ず |
| `proposals[].evidence[].line` | 整数 | 必ず |
| `proposals[].evidence[].name` | 文字 | 必ず |
| `proposals[].proposalId` | 文字 | 必ず |
| `proposals[].spec.acceptanceCriteria` | 文字の並び | 必ず |
| `proposals[].spec.assumptions` | 文字の並び | 必ず |
| `proposals[].spec.dependencies` | 文字の並び | 必ず |
| `proposals[].spec.inScope` | 文字の並び | 必ず |
| `proposals[].spec.openQuestions` | 文字の並び | 必ず |
| `proposals[].spec.outOfScope` | 文字の並び | 必ず |
| `proposals[].spec.purpose` | 文字 | 必ず |
| `proposals[].spec.responsibilities` | 文字の並び | 必ず |
| `proposals[].spec.title` | 文字 | 必ず |
| `snapshotId` | 文字 | 必ず |

断り:

- `stale_orphan_investigation`: 調べた後に、コードかドメインが変わりました。画面を読み直してください。
- `gate_a_required: approve the spec-derived domain baseline before orphan investigation`: 先に、仕様からドメインを作って確定してください。
- `gate_a_stale: the approved ontology changed; review the baseline and approve Gate A again`: 確定した後に、ドメインの定義が変わりました。もう一度、仕様からドメインを作って確定してください。
- `draft synthesis requires a real LLM. LUDIARS uses the claude CLI (claude -p, no API key) — ensure `claude` is on PATH or set ANATOMIA_LLM_BACKEND to a non-stub backend. Pass noLlm=true to use the deterministic skeleton seed instead.`: AI を使えません。サーバの PC で、AI の道具が動くかを確かめてください。
- `orphan-domain LLM returned no JSON object`: AI の答えを読めませんでした。もう一度試してください。
- `orphan-domain LLM response requires non-empty name and description`: AI の答えに、名前か説明がありませんでした。もう一度試してください。
- `snapshotId is required`: 送った中身の形が違います。画面を読み直してください。
- `body must be JSON`: 送った中身の形が違います。画面を読み直してください。
- `flow requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

何も書かない。群を選ぶ `groupIds` も受ける。送らなければ全部で、今の画面も全部を送っている。

### `domain.orphan.approve`

群の下書きを 1 つ、補足を付けて確定する。段は `human`。行う前に確かめる。使うパーツ: `orphan-draft`

**Anatomia (C++) に、まだ口が無い。** 今の口 (`POST …/flow/orphan-apply`) は、下書きの全部を、補足を書き込んだ並びで受ける。今の画面は JSON の文をそのまま直させている。下書きはサーバの側が持ち、番号と、直した欄と補足だけを受ける形が要る。 想定する口: `POST /api/projects/:id/flow/orphan-proposals/approve`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字、200 文字まで | 必須 | 入力欄「名前」 |
| `description` | 文字、4000 文字まで | 必須 | 入力欄「説明」 |
| `purpose` | 文字、4000 文字まで | 必須 | 入力欄「仕様の目的」 |
| `humanSupplement` | 文字、8000 文字まで | 必須 | 入力欄「人からの補足」 |
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `snapshotId` | 文字 | 必須 | `{$result.snapshotId}` |
| `proposalId` | 文字 | 必須 | `{proposalId}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `stale_orphan_proposal`: 下書きを作った後に、コードかドメインが変わりました。下書きを作り直してください。
- `gate_a_required: approve the spec-derived domain baseline before orphan investigation`: 先に、仕様からドメインを作って確定してください。
- `gate_a_stale: the approved ontology changed; review the baseline and approve Gate A again`: 確定した後に、ドメインの定義が変わりました。もう一度、仕様からドメインを作って確定してください。
- `flow requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

## 移る先

`#domain-drafts`、`#project`、`#source`
