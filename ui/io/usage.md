# 使用量 (`usage`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

AI の使用量と、前の答えを使い回せた割合です。

開く所: `#usage`、メニューにある

必須パーツ:

- `cost-feed`: どのサービスが、どれだけ AI を使ったかを見ます。
- `cache-stats`: 同じ事を何度も AI に聞いていないかを見ます。

## 読む

### `cost.feed.read`

各サービスが送ってきた、AI の使用量と金額。段は `read`。使うパーツ: `cost-feed`

今の口: `GET /api/cost-feed`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `byModel[].cacheCreationTokens` | 数 | 必ず |
| `byModel[].cacheReadTokens` | 数 | 必ず |
| `byModel[].calls` | 数 | 必ず |
| `byModel[].costUsd` | 数 | 必ず |
| `byModel[].inputTokens` | 数 | 必ず |
| `byModel[].key` | 文字 | 必ず |
| `byModel[].outputTokens` | 数 | 必ず |
| `byModel[].sessions` | 整数 | 必ず |
| `byService[].cacheCreationTokens` | 数 | 必ず |
| `byService[].cacheReadTokens` | 数 | 必ず |
| `byService[].calls` | 数 | 必ず |
| `byService[].costUsd` | 数 | 必ず |
| `byService[].inputTokens` | 数 | 必ず |
| `byService[].key` | 文字 | 必ず |
| `byService[].outputTokens` | 数 | 必ず |
| `byService[].sessions` | 整数 | 必ず |
| `total.calls` | 数 | 必ず |
| `total.costUsd` | 数 | 必ず |
| `total.sessions` | 整数 | 必ず |
| `updatedAt` | 時刻 (ミリ秒) (空あり) | 必ず |

1 件も無い時: 「まだありません。」

### `cache.stats.read`

前の答えを使い回せた割合。段は `read`。使うパーツ: `cache-stats`

今の口: `GET /api/cache-stats`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `enabled` | 真偽 | 必ず |
| `logPath` | 文字 | 無い時がある |
| `report` | 組 | 無い時がある |
| `report.estimatedCallsSaved` | 数 | 無い時がある |
| `report.estimatedTokensSaved` | 数 | 無い時がある |
| `report.global.gets` | 整数 | 無い時がある |
| `report.global.hits` | 整数 | 無い時がある |
| `report.global.misses` | 整数 | 無い時がある |
| `report.llmCalls` | 数 | 無い時がある |
| `report.tokens.cacheCreationTokens` | 数 | 無い時がある |
| `report.tokens.cacheReadTokens` | 数 | 無い時がある |
| `report.tokens.inputTokens` | 数 | 無い時がある |
| `report.tokens.outputTokens` | 数 | 無い時がある |

記録するファイルをサーバに設定した時だけ数える。金額 (`cost`) も返るが、今の画面は出していない。

### `cache.stats.rows`

使い回せた数を、種類とセッションごとに並べた物。段は `read`。使うパーツ: `cache-rows`

**Anatomia (C++) に、まだ口が無い。** 今の答え (`/api/cache-stats`) は、種類とセッションの名前を名前にした組で返す。宣言の表が回せるのは並びだけなので、並びで返す口が要る。 想定する口: `GET /api/cache-stats/rows`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `namespaces[].gets` | 整数 | 必ず |
| `namespaces[].hits` | 整数 | 必ず |
| `namespaces[].name` | 文字 | 必ず |
| `sessions[].gets` | 整数 | 必ず |
| `sessions[].hits` | 整数 | 必ず |
| `sessions[].name` | 文字 | 必ず |

1 件も無い時: 「まだ記録がありません。」
