# コード (`source`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#source`

受け取る値 (`#source?名前=値`): `project`、`file`、`line` (初めは 1)

必須パーツ:

- `source-code`: 見つけた関数の、実際のコードと呼び出しを読みます。

## 読む

### `source.viewer.status`

Tela でコードを開けるか。段は `read`。使うパーツ: `source-open`

今の口: `GET /api/projects/:id/source-view/status`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `configured` | 真偽 | 必ず |
| `local` | 真偽 | 必ず |
| `message` | 文字 | 無い時がある |

### `source.content.read`

コードの中身と、その行を含む関数の呼び出し元と先。段は `read`。使うパーツ: `source-code`

今の口: `GET /api/projects/:id/source-view/content`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `file` | 文字、1000 文字まで | 必須 | `{$props.file}` |
| `line` | 整数 | 必須 | `{$props.line\|num}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `enclosing` | 組 (空あり) | 必ず |
| `enclosing.callees[].anchor` | 文字 | 無い時がある |
| `enclosing.callees[].file` | 文字 | 無い時がある |
| `enclosing.callees[].line` | 整数 | 無い時がある |
| `enclosing.callees[].name` | 文字 | 無い時がある |
| `enclosing.callers[].anchor` | 文字 | 無い時がある |
| `enclosing.callers[].file` | 文字 | 無い時がある |
| `enclosing.callers[].line` | 整数 | 無い時がある |
| `enclosing.callers[].name` | 文字 | 無い時がある |
| `enclosing.enclosingType` | 文字 (空あり) | 無い時がある |
| `enclosing.endLine` | 整数 | 無い時がある |
| `enclosing.name` | 文字 | 無い時がある |
| `enclosing.startLine` | 整数 | 無い時がある |
| `enclosing.truncated` | 真偽 | 無い時がある |
| `file` | 文字 | 必ず |
| `line` | 整数 | 必ず |
| `lineCount` | 整数 | 必ず |
| `lines` | 文字の並び | 必ず |
| `stale` | 真偽 | 必ず |
| `start` | 整数 | 必ず |

1 件も無い時: 「呼び出し元はありません。」、「呼び出し先はありません。」

断り:

- `unknown-project`: このプロジェクトは登録されていません。
- `invalid-request`: 送った中身の形が違います。画面を読み直してください。
- `outside-repository`: プロジェクトの外のファイルは開けません。
- `not-analyzed`: 解析していないファイルです。
- `missing-file`: ファイルがありません。消えたか、名前が変わっています。
- `not-a-file`: ファイルではない物が選ばれています。
- `too-large`: 大きすぎて開けません。
- `not-utf8`: 文字として読めないファイルです。
- `line-out-of-range`: その行はありません。ファイルが変わったかもしれません。

断りは `error` ではなく `reason` に語を、`message` に日本語の訳を入れて返る。`stale` は、解析した後に変わったファイルの印。行は 1 から数える。

## 行う

### `source.viewer.launch`

サーバの PC の Tela でコードを開く。段は `write`。行う前に確かめる。使うパーツ: `source-open`

今の口: `POST /api/projects/:id/source-view/launch`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `file` | 文字、1000 文字まで | 必須 | `{$props.file}` |
| `line` | 整数 | 必須 | `{$props.line\|num}` |
| `acceptStale` | 真偽 | 任意 | `true` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `stale`: 解析した後に、ファイルが変わっています。解析し直すか、「変わった後のファイルのまま開く」を使ってください。
- `not-configured`: Tela の場所がサーバに設定されていません。
- `viewer-missing`: 設定した場所に Tela がありません。
- `font-missing`: Tela で使う文字のファイルがありません。
- `launch-failed`: Tela を起動できませんでした。
- `remote-client`: Tela は、サーバの PC で開いた画面からだけ使えます。
- `forwarded`: 中継を通した画面からは、Tela を開けません。
- `cross-origin`: 別のサイトからは、Tela を開けません。
- `unknown-project`: このプロジェクトは登録されていません。
- `invalid-request`: 送った中身の形が違います。画面を読み直してください。
- `outside-repository`: プロジェクトの外のファイルは開けません。
- `not-analyzed`: 解析していないファイルです。
- `missing-file`: ファイルがありません。消えたか、名前が変わっています。
- `not-a-file`: ファイルではない物が選ばれています。
- `too-large`: 大きすぎて開けません。
- `not-utf8`: 文字として読めないファイルです。
- `line-out-of-range`: その行はありません。ファイルが変わったかもしれません。
- `unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>`: この画面からの書き込みは許されていません。サーバの鍵の設定を確かめてください。

断りは `error` ではなく `reason` に語を、`message` に日本語の訳を入れて返る。サーバの PC で開いた画面からだけ受ける。画面の口 (`/ui/v1/act`) を通す時も、元の画面がその PC かを同じに確かめる事。

## 移る先

`#code-domains`、`#project`、`#source`
