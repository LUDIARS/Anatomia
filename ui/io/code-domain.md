# コードのドメインの中身 (`code-domain`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#code-domain`

受け取る値 (`#code-domain?名前=値`): `project`、`domain`

必須パーツ:

- `code-domain-specs`: 何をするドメインかを、仕様から確かめます。
- `source-candidates`: 属する関数のコードを開きます。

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

### `view.domain.read`

ドメインごとの、根拠の仕様と、機能のまとまり。段は `read`。使うパーツ: `code-domain-graph`、`code-domain-specs`

今の口: `GET /api/projects/:id/web/domain-view`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `data.graphByDomain` | 組 | 必ず |
| `data.views[].conforms` | 真偽 | 必ず |
| `data.views[].description` | 文字 (空あり) | 必ず |
| `data.views[].domain` | 文字 | 必ず |
| `data.views[].implementorCount` | 整数 | 必ず |
| `data.views[].specRefs[].clauseId` | 文字 | 必ず |
| `data.views[].specRefs[].confidence` | 数 | 必ず |
| `data.views[].specRefs[].evidence` | `explicit` `structural` `semantic` | 必ず |
| `data.views[].specRefs[].excerpt` | 文字 | 必ず |
| `data.views[].specRefs[].file` | 文字 | 必ず |
| `data.views[].specRefs[].heading` | 文字 | 必ず |
| `data.views[].violationCount` | 整数 | 必ず |

1 件も無い時: 「このドメインは、今の中身にありません。」、「つながる仕様がありません。」

断り:

- `not-prepared`: 画面用のデータがまだありません。「画面用のデータを作る」を押してください。
- `web cache requires manager mode`: サーバが、複数のプロジェクトを扱う形で動いていません。起動のし方を確かめてください。

まとまりと図は、ドメインの名前を名前にした組で返る。

### `source.candidates.read`

ドメインに属する関数と、その場所。段は `read`。使うパーツ: `source-candidates`

今の口: `GET /api/projects/:id/source-view/candidates`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `domain` | 文字、200 文字まで | 必須 | `{$props.domain}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `candidates[].anchor` | 文字 | 必ず |
| `candidates[].enclosingType` | 文字 (空あり) | 必ず |
| `candidates[].file` | 文字 | 必ず |
| `candidates[].line` | 整数 | 必ず |
| `candidates[].name` | 文字 | 必ず |

1 件も無い時: 「関数がないか、絞り込みに当たる物がありません。」

断り:

- `unknown-project`: このプロジェクトは登録されていません。
- `invalid-request`: 送った中身の形が違います。画面を読み直してください。
- `unknown-domain`: このドメインは見つかりません。

断りは `error` ではなく `reason` に語を、`message` に日本語の訳を入れて返る。行は 1 から数える。

### `view.domain.parts`

ドメイン 1 つの、機能のまとまり、合わない関数、使っている物、属する画面。段は `read`。使うパーツ: `code-domain-parts`

**Anatomia (C++) に、まだ口が無い。** 今の答え (`/web/domain-view`) はまとまりを、ドメインの名前を名前にした組で返すので、宣言から引けない。合わない関数、使っている物 (`/web/access-patterns`)、画面 (`/screens`) は、今は画面がドメインの名前で選び分けている (`domain-view-logic.js`)。 想定する口: `GET /api/projects/:id/web/domain-view/:domain`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |
| `domain` | 文字、200 文字まで | 必須 | `{$props.domain}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `access[].file` | 文字 | 必ず |
| `access[].how` | 文字の並び | 必ず |
| `access[].id` | 文字 | 必ず |
| `access[].kind` | `singleton` `service-locator` `facade` `network` | 必ず |
| `access[].name` | 文字 | 必ず |
| `access[].target` | 文字 (空あり) | 必ず |
| `misfits[].anchor` | 文字 | 必ず |
| `misfits[].attractedTies` | 整数 | 必ず |
| `misfits[].attractedTo` | 文字 | 必ず |
| `misfits[].homeTies` | 整数 | 必ず |
| `misfits[].name` | 文字 | 必ず |
| `modularity` | 数 | 必ず |
| `modules[].cohesion` | 数 (空あり) | 必ず |
| `modules[].domainAnchors` | 整数 | 必ず |
| `modules[].label` | 文字 | 必ず |
| `modules[].moduleAnchors` | 整数 | 必ず |
| `modules[].moduleId` | 文字 | 必ず |
| `screens[].file` | 文字 | 必ず |
| `screens[].id` | 文字 | 必ず |
| `screens[].kind` | 文字 | 必ず |
| `screens[].name` | 文字 | 必ず |
| `screens[].route` | 文字 (空あり) | 必ず |
| `screens[].stack` | `web` `unity` `native` | 必ず |

1 件も無い時: 「まとまりはありません。」、「ありません。」、「使っていません。」、「このドメインの画面は見つかっていません。」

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

`#code-domains`、`#project`、`#source`
