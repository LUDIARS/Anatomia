# 仕様からドメインを作る (`domain-drafts`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

1. 案を作る、2. 読んで確定する、3. どこにも入らない関数を確かめる、の順に進めます。

開く所: `#domain-drafts`。Anatomia 自身の画面でだけ開ける

受け取る値 (`#domain-drafts?名前=値`): `project`、`applied`

必須パーツ:

- `domain-draft`: AI の案を人が読み、正しい分け方として確定します。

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

### `domain.draft.propose`

仕様から、ドメインの案を AI で作る。段は `write`。使うパーツ: `domain-draft`

今の口: `POST /api/projects/:id/flow/draft`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `dir` | 文字 | 必ず |
| `drafts` | 並び | 必ず |
| `drafts[].description` | 文字 | 必ず |
| `drafts[].mechanics` | 文字の並び | 必ず |
| `drafts[].name` | 文字 | 必ず |
| `drafts[].namePatterns` | 文字の並び | 必ず |
| `drafts[].pathPatterns` | 文字の並び | 必ず |
| `drafts[].rationale` | 文字 | 必ず |
| `drafts[].specRefs` | 文字の並び | 必ず |
| `overrideCandidates` | 文字の並び | 必ず |
| `preview.added` | 文字の並び | 必ず |
| `preview.preserved` | 文字の並び | 必ず |
| `preview.updated` | 文字の並び | 必ず |
| `snapshotId` | 文字 | 必ず |

断り:

- `flow requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `draft synthesis requires a real LLM. LUDIARS uses the claude CLI (claude -p, no API key) — ensure `claude` is on PATH or set ANATOMIA_LLM_BACKEND to a non-stub backend. Pass noLlm=true to use the deterministic skeleton seed instead.`: AI を使えません。サーバの PC で、AI の道具が動くかを確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

何も書かない。AI を呼ぶので、行う操作にした。AI を使わない作り方 (`noLlm`)、名前での絞り込み (`only`)、Discord の添付 (`discordMessageUrl`) も受けるが、今の画面は送らない。

### `domain.draft.apply-one`

ドメインの案を 1 つ、直した中身で確定する。段は `human`。行う前に確かめる。使うパーツ: `domain-draft`

**Anatomia (C++) に、まだ口が無い。** 今の口 (`POST …/flow/apply`) は、案の全部を並びで 1 度に受ける。今の画面は JSON の文をそのまま直させている。1 つずつ、欄ごとに受け、並びの欄は 1 行に 1 つ書いた文で受ける形が要る。1 つ確定しても、ほかの案を古い扱いにしない事。 想定する口: `POST /api/projects/:id/flow/drafts/apply-one`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字、200 文字まで | 必須 | 入力欄「名前」 |
| `description` | 文字、4000 文字まで | 必須 | 入力欄「説明」 |
| `pathPatterns` | 文字、4000 文字まで | 任意 | 入力欄「ファイルの場所の形」 |
| `namePatterns` | 文字、4000 文字まで | 任意 | 入力欄「名前の形」 |
| `specRefs` | 文字、4000 文字まで | 任意 | 入力欄「根拠の仕様」 |
| `mechanics` | 文字、4000 文字まで | 任意 | 入力欄「中の仕組み」 |
| `rationale` | 文字、4000 文字まで | 任意 | 入力欄「この分け方にした訳」 |
| `override` | 真偽 | 任意 | 入力欄「人が確定した同じ名前の物があっても、書き換える」 |
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `snapshotId` | 文字 | 必須 | `{$result.snapshotId}` |
| `draft` | 文字、200 文字まで | 必須 | `{name}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `stale_domain_proposal`: 案を作った後に、仕様かドメインが変わりました。案を作り直してください。
- `explicit_domain_override_required`: 人が確定したドメインと名前が重なっています。書き換えてよいかを決めてください。
- `flow requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

### `domain.change.apply-drafts`

ドメインの案を確定し、どこにも入らない関数を数える。段は `human`。行う前に確かめる。使うパーツ: `domain-draft`

今の口: `POST /api/projects/:id/flow/apply`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `confirmApply` | 真偽 | 必須 | `true` |
| `snapshotId` | 文字 | 必須 | `{$result.snapshotId}` |
| `drafts` | 並び | 必須 | `{$result.drafts}` |
| `overrideNames` | 文字の並び | 必須 | `[]`、`{$result.overrideCandidates}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `applied.added` | 文字の並び | 必ず |
| `applied.preserved` | 文字の並び | 必ず |
| `applied.updated` | 文字の並び | 必ず |
| `next` | `orphan-review` `registry-sync-required` `orphan-reinspection-required` | 必ず |
| `warning` | 文字 | 無い時がある |

断り:

- `stale_domain_proposal`: 案を作った後に、仕様かドメインが変わりました。案を作り直してください。
- `explicit_domain_override_required`: 人が確定したドメインと名前が重なっています。書き換えてよいかを決めてください。
- `human_confirmation_required`: 確かめの返事が届いていません。もう一度押してください。
- `body must be JSON`: 送った中身の形が違います。画面を読み直してください。
- `drafts must be an array`: 送った中身の形が違います。画面を読み直してください。
- `overrideNames must be an array`: 送った中身の形が違います。画面を読み直してください。
- `overrideNames must not contain duplicates`: 送った中身の形が違います。画面を読み直してください。
- `snapshotId is required`: 送った中身の形が違います。画面を読み直してください。
- `flow requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

プロジェクトの中のドメインの定義のファイルに書く。書けた後の続きが失敗した時は、断らずに 202 と `warning` (英語) を返す。案の中身の誤りは、場所の入った英語の文で断る。

## 移る先

`#orphans`、`#project`、`#project-settings`
