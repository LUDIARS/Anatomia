# テストの案 (`test-suggestions`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

今の口は、入れ子の形でしか受けないので、まだ動きません。

開く所: `#test-suggestions`

受け取る値 (`#test-suggestions?名前=値`): `project`

必須パーツ:

- `test-suggest`: 直した事に対して、足すとよいテストを知ります。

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

### `test.suggestion.request`

直した事から、テストの案を作ってもらう。段は `write`。使うパーツ: `test-suggest`

**Anatomia (C++) に、まだ口が無い。** 今の口 (`POST /api/projects/:id/test-suggestions`) は、目的、直したファイル、重く見るドメインを、入れ子の組と並びで受ける。今の画面は、行と区切りで書いた文を自分で読み解いて組にしている (`index.html` の augurFocusedTesting)。欄ごとの文のままで受け、サーバが読み解く形が要る。 想定する口: `POST /api/projects/:id/test-suggestions/request`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `kind` | `bug_fix` `regression` `new_feature` `refactor` `performance` `stability` `security` `unknown` | 必須 | 入力欄「何をしたか」 |
| `description` | 文字、4000 文字まで | 必須 | 入力欄「中身」 |
| `desiredOutcome` | 文字、4000 文字まで | 任意 | 入力欄「こうなってほしい」 |
| `changedFiles` | 文字、8000 文字まで | 任意 | 入力欄「変えたファイル」 |
| `focus` | 文字、8000 文字まで | 任意 | 入力欄「重く見るドメイン」 |
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `notes` | 文字の並び | 必ず |
| `source` | 文字 | 必ず |
| `strategy` | `minimal` `behavior_preserving` `contract_first` `test_first` `investigate_first` (空あり) | 必ず |
| `suggestions[].confidence` | 数 | 必ず |
| `suggestions[].draft.description` | 文字 | 必ず |
| `suggestions[].draft.framework` | 文字 | 無い時がある |
| `suggestions[].draft.outline` | 文字の並び | 無い時がある |
| `suggestions[].id` | 文字 | 必ず |
| `suggestions[].kind` | `unit` `integration` `contract` `e2e` `performance` `regression` `security` `flaky` | 必ず |
| `suggestions[].priority` | `critical` `high` `medium` `low` | 必ず |
| `suggestions[].rationale` | 文字 | 必ず |
| `suggestions[].targetFiles` | 文字の並び | 無い時がある |
| `suggestions[].title` | 文字 | 必ず |
| `summary` | 文字 | 必ず |

断り:

- `Augur is not available`: テストの案を作るサービスが動いていません。
- `Augur plan request failed`: テストの案を作るサービスに、断られました。
- `Augur returned a response that is not JSON`: テストの案を作るサービスの答えを、読めませんでした。
- `objective.description is required`: 中身を書いてください。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

## 移る先

`#project`
