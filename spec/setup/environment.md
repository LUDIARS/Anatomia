# setup: 環境・依存・環境変数

## 必要環境

- **Node.js 20+**（ESM / `package.json` `"type": "module"`）。
- ネイティブ/WASM 依存（`kuzu`, `web-tree-sitter` / `tree-sitter-wasms`）を含むため、初回は
  `npm install` でビルドが走る。
- `redis` は **optionalDependency**（共有キャッシュを Redis に置くときだけ要る。未導入でも動く）。

## インストール & ビルド

```sh
git clone https://github.com/LUDIARS/Anatomia.git
cd Anatomia
npm install
npm run build      # tsc → dist/  （bin は dist/ をロードするため必須）
```

CLI / MCP の入口（`bin/anatomia.mjs` / `bin/anatomia-mcp.mjs`）は `.ts` ソースではなく
`dist/` を読む。**コード変更後は必ず `npm run build`**。

## npm スクリプト

| コマンド | 内容 |
|---|---|
| `npm run build` | `tsc` で `dist/` を生成 |
| `npm run typecheck` | `tsc --noEmit` |
| `npm test` | `vitest run`（全テスト） |
| `npm run measure` | `node scripts/measure.mjs`（ハッシュ命中率 / 束決定性 / verify 精度） |

## 環境変数

### Anatomia home / プロジェクト
| 変数 | 効果 |
|---|---|
| `ANATOMIA_HOME` | レジストリ（`projects.json`）と増分キャッシュ（`cache/`）の置き場所。未設定は `<cwd>/.anatomia/projects.json` があればそこ、無ければ `<os.homedir()>/.anatomia`（運用の既定はホーム 1 か所）。`web --home <dir>` で上書き可（→ data/project-cache.md） |
| `ANATOMIA_PLUGIN_DIR` | ドメインオントロジー plugin dir（`.json` / `.mjs`）。プロジェクト単位の `ontologyDir` でも指定可（→ feature/domain-detection.md） |
| `ANATOMIA_DISCORD_BOT_TOKEN` | Web `/flow/draft` が Discord message/forum thread の Markdown/text 添付を取得する Bot token。message lookup 以外へ転送しない（→ feature/domain-authoring.md） |

### 実 LLM / embedder（任意）
埋め込み API の URL が未指定ならハッシュ方式を使う。LLM は `ANATOMIA_LLM_BACKEND` の明示値を優先し、未指定なら API キーがある場合に Anthropic SDK、ない場合に Claude CLI を選ぶ。オフライン実行には `ANATOMIA_LLM_BACKEND=stub` を明示する。Web の一部の生成・検索機能はこの設定では利用できない。

| 変数 | 効果 |
|---|---|
| `ANTHROPIC_API_KEY` | LLM 蒸留を有効化（既定モデル `claude-opus-4-8`） |
| `ANATOMIA_LLM_MODEL` | LLM モデル上書き |
| `ANATOMIA_EMBED_BASE_URL` / `_API_KEY` / `_MODEL` / `_DIM` | OpenAI 互換 embedder（ローカル Ollama 可） |

### キャッシュ backend（優先度 = Redis > File > memory、→ data/llm-cache.md）
| 変数 | 効果 |
|---|---|
| `ANATOMIA_CACHE_REDIS` | `redis://…`。LLM 蒸留キャッシュを Redis（org 横断共有）に置く。`redis` 未導入/到達不可なら無言で no-op に degrade |
| `ANATOMIA_CACHE_REDIS_TTL` | Redis 保持上限（秒） |
| `ANATOMIA_CACHE_DIR` | LLM 蒸留キャッシュを per-machine 永続 file store（content-addressed）に置く。未設定はプロセス内メモリ（hermetic） |

### キャッシュ計測（任意）
| 変数 | 効果 |
|---|---|
| `ANATOMIA_CACHE_LOG` | cache の hit/miss と LLM token 使用量を JSONL transcript に追記（MCP / web 経路）。`anatomia cache-stats` で集計。未設定は計測 off（ゼロオーバヘッド） |
| `ANATOMIA_SESSION_ID` | transcript の session タグ上書き（Lictor 等が端末セッションと cache イベントを対応付ける）。未設定は `pid-時刻` を自動採番 |

### サービス間の接続（任意、C++ 版だけ）
| 変数 | 効果 |
|---|---|
| `ANATOMIA_SERVICE_LINK_KEY` ほか | ほかのサービスからの要求を受ける口を開く。一覧と決まりは [interface/common.md](../interface/common.md#つなぎ方)。未設定なら開かない |
## 環境変数台帳

`src/` と `bin/` の参照50件に加え、テスト判定用の `NODE_ENV`・`VITEST`、開発スクリプト固有の4件も記載する。テストのソースは集計から外す。直接の参照、定数を介した参照、タスク発行先ごとの条件分岐を TypeScript の構文木から取得する。

`node scripts/native/entry-inventory.mjs --write` で [Web の台帳](../interface/web.md#ルート台帳)と一緒に再生成し、`--check` で一致を確認する。正解データの作成には Node 22 を使う。`retune` は分類定義を削除・更新するため、検証では必ず専用の隔離コピーを使う。

<!-- begin scripts/native/entry-inventory.mjs -->
| 変数 | 動作 | 参照元 |
|---|---|---|
| `ANATOMIA_AUGUR_DIR` | テスト提案を実行する Augur の場所。既定は ../Augur | `src/adapters/augur.ts` |
| `ANATOMIA_BUILTIN_DOMAINS` | 組み込みドメインの選択。all、none またはカンマ区切りの名前 | `src/domains/ontology.ts` |
| `ANATOMIA_CACHE_DIR` | LLM のファイルキャッシュ。Redis 未指定時に使用 | `src/cache/resolve.ts` |
| `ANATOMIA_CACHE_LOG` | キャッシュの参照と LLM の使用量を書き出す JSONL | `src/adapters/cli.ts`、`src/adapters/mcp.ts`、`src/adapters/web/routes/cache.ts`、`src/adapters/web/server.ts`、`src/cache/transcript.ts` |
| `ANATOMIA_CACHE_REDIS` | LLM キャッシュ用 Redis の URL | `src/cache/resolve.ts` |
| `ANATOMIA_CACHE_REDIS_TTL` | LLM キャッシュを Redis に保持する秒数 | `src/cache/resolve.ts` |
| `ANATOMIA_CALLER` | CLI などの呼び出し元ラベル。未指定や形式不正は unknown | `src/adapters/cli.ts`、`src/obs/request-usage.ts` |
| `ANATOMIA_CLAUDE_BIN` | claude-cli 使用時の実行ファイル | `src/providers/index.ts` |
| `ANATOMIA_COST_CALL_INPUT_TOKENS` | 実測がない場合の1回当たりの入力トークン数。既定1500 | `src/cache/cost-estimate.ts` |
| `ANATOMIA_COST_CALL_OUTPUT_TOKENS` | 同じく出力トークン数。既定400 | `src/cache/cost-estimate.ts` |
| `ANATOMIA_COST_INPUT_PER_MTOK` | 入力100万トークン当たりの見積単価（米ドル）。既定5 | `src/cache/cost-estimate.ts` |
| `ANATOMIA_COST_LOG` | サービス別の費用集計を保存するログ | `src/cost/feed.ts` |
| `ANATOMIA_COST_MODEL` | 費用見積のモデル名。既定 claude-opus-4-8 | `src/cache/cost-estimate.ts` |
| `ANATOMIA_COST_OUTPUT_PER_MTOK` | 出力100万トークン当たりの見積単価（米ドル）。既定25 | `src/cache/cost-estimate.ts` |
| `ANATOMIA_DISCORD_BOT_TOKEN` | Discord 添付を読む Bot 資格情報 | `src/adapters/web/server.ts` |
| `ANATOMIA_EMBED_API_KEY` | 埋め込み API の資格情報 | `src/providers/index.ts` |
| `ANATOMIA_EMBED_BASE_URL` | OpenAI 互換の埋め込み API。未指定時はローカルのハッシュ方式 | `src/providers/index.ts` |
| `ANATOMIA_EMBED_DIM` | 埋め込みベクトルの次元数 | `src/providers/index.ts` |
| `ANATOMIA_EMBED_MODEL` | 埋め込みモデル名 | `src/providers/index.ts` |
| `ANATOMIA_HOME` | 登録情報と解析キャッシュの保存先 | `src/project/store.ts` |
| `ANATOMIA_IDLE_SHUTDOWN_MS` | Web の無通信終了までのミリ秒。既定3時間、0以下で停止機能を無効化 | `src/adapters/web/idle.ts` |
| `ANATOMIA_INTEGRAL_JUDGE_MODEL` | integral の判定モデル。既定 sonnet | `src/adapters/cli.ts`、`src/adapters/web/server.ts` |
| `ANATOMIA_LINK_PROMOTE_STREAK` | 仕様リンクの昇格に必要な連続回数。正整数、既定3 | `src/spec/stability.ts` |
| `ANATOMIA_LLM_BACKEND` | anthropic、claude-cli または明示的なオフライン用 stub | `src/providers/index.ts` |
| `ANATOMIA_LLM_MODEL` | カード蒸留に使うモデル ID またはロール | `src/providers/index.ts` |
| `ANATOMIA_PLUGIN_DIR` | ドメイン定義を読む場所 | `src/adapters/cli.ts`、`src/core.ts`、`src/plugins/loader.ts`、`src/review/pr-diff.ts` |
| `ANATOMIA_REFACTORING_TASK_SINK` | 承認済みリファクタリングタスクの発行先。memoria（既定）または cc | `src/adapters/refactoring-task-sink.ts` |
| `ANATOMIA_RESULT_CACHE_REDIS` | 解析結果テキスト用 Redis の URL（redis または rediss） | `src/cache/redis-text-store.ts` |
| `ANATOMIA_RESULT_CACHE_TTL_SECONDS` | 解析結果の Redis 保持秒数。正整数、既定3600 | `src/cache/redis-text-store.ts` |
| `ANATOMIA_RETUNE_MODEL` | Web の提案生成モデル。既定 sonnet | `src/adapters/web/server.ts` |
| `ANATOMIA_SEARCH_MODEL` | 準備済み Web 索引の検索モデル。既定 haiku | `src/adapters/web/server.ts` |
| `ANATOMIA_SESSION_ID` | キャッシュ計測のセッション識別子 | `src/cache/transcript.ts` |
| `ANATOMIA_SPEC_REPO` | measure が spec/ を探すリポジトリ | `scripts/measure.mjs` |
| `ANATOMIA_TELA_FONT` | Tela の等幅 TrueType フォントのパス | `src/adapters/web/source-view-launch.ts` |
| `ANATOMIA_TELA_FONT_SIZE` | Tela の文字サイズ。8〜48の整数 | `src/adapters/web/source-view-launch.ts` |
| `ANATOMIA_TELA_SOURCE_BIN` | ローカルで起動する Tela ソースビューアのパス | `src/adapters/web/source-view-launch.ts` |
| `ANATOMIA_VESTIGIUM` | 0 で Vestigium による記録を停止 | `src/obs/vestigium.ts` |
| `ANATOMIA_WEB_TOKEN` | Web の変更要求に必要な Bearer 値。非ループバック待受時は必須 | `src/adapters/web/auth.ts` |
| `ANTHROPIC_API_KEY` | Anthropic SDK の資格情報。バックエンド未指定時は選択にも使用 | `src/providers/index.ts` |
| `AUGUR_CONTRACT_LOG_RETENTION_DAYS` | Web の契約ログ保持日数。0以上の整数、既定7 | `src/adapters/web/contracts/runtime.ts` |
| `CONCORDIA_COST_ONESHOT_QUEUE` | 費用通知失敗時に追記する JSONL | `src/providers/concordia-cost.ts` |
| `CONCORDIA_HOST` | 費用通知先 URL 未指定時のホスト。既定 127.0.0.1 | `src/providers/concordia-cost.ts` |
| `CONCORDIA_PORT` | 費用通知先 URL 未指定時のポート。既定11111 | `src/providers/concordia-cost.ts` |
| `CONCORDIA_TASK_WORKFLOW_URL` | cc 選択時のタスク発行 URL | `src/adapters/refactoring-task-sink.ts` |
| `CONCORDIA_URL` | プロジェクトコードの取得先と費用通知の基点 URL | `src/map/project-codes.ts`、`src/providers/concordia-cost.ts` |
| `EXCUBITOR_SERVICE_VERSION` | `/api/health` が返す版。前後の空白を除いて空なら unknown | `src/adapters/web/routes/health.ts` |
| `MEMORIA_TASK_URL` | memoria 選択時のタスク発行 URL | `src/adapters/refactoring-task-sink.ts` |
| `NODE_ENV` | test で Vestigium とクラッシュ記録を停止 | `src/obs/vestigium.ts` |
| `RETUNE_HALT_AFTER` | 人間の判断を求めるまでの自動反復数。既定2 | `src/domains/retune/state.ts` |
| `RETUNE_LARGE_PERCENTILE` | retune で大きいノードを分ける分位点 | `scripts/retune.mjs` |
| `RETUNE_MAX_MODULES_PER_DOMAIN` | 分割判断に使うドメイン別モジュール数の上限。既定6 | `src/domains/retune/steps.ts` |
| `RETUNE_MIN_NODES_PER_MODULE` | 統合判断に使うモジュール別ノード数の下限。既定3 | `src/domains/retune/steps.ts` |
| `RETUNE_PROJECT` | retune の成果物のプロジェクト ID。既定 anatomia | `scripts/retune.mjs` |
| `RETUNE_REPO` | retune が書き換えるリポジトリ。既定は作業ディレクトリ | `scripts/retune.mjs` |
| `VESTIGIUM_LOGS_DIR` | 要求記録の集計と契約ログの保存ディレクトリ | `src/adapters/web/contracts/runtime.ts`、`src/obs/request-usage-report.ts` |
| `VESTIGIUM_RETENTION_DAYS` | Vestigium の保持日数。既定14 | `src/obs/vestigium.ts` |
| `VITEST` | true でテスト時の Vestigium とクラッシュ記録を停止 | `src/obs/vestigium.ts` |
<!-- end scripts/native/entry-inventory.mjs -->

## 起動経路

- **CLI**: `node bin/anatomia.mjs <subcommand>`（→ interface/cli.md）。
- **MCP（常駐）**: `.mcp.json` に `bin/anatomia-mcp.mjs` を登録（→ interface/mcp.md、`docs/mcp-setup.md`）。
- **Web パネル（常駐）**: `node bin/anatomia.mjs web --port 4200 [--home <dir>]`（→ interface/web.md）。

詳細な解析手順は [feature/analysis-procedure.md](../feature/analysis-procedure.md)。
