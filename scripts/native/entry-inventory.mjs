// Machine inventory of literal Hono registrations (including static assets)
// and actual environment reads, not prose, test cases or generated game macros.
import assert from "node:assert/strict";
import { readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import ts from "typescript";
import { root } from "./entry-fixture.mjs";

const read = path => readFileSync(join(root, path), "utf8");
const dev = ["measure", "retune", "self-analyze"].map(key => "scripts/" + key + ".mjs");
const files = folder => readdirSync(join(root, folder), { recursive: true })
  .map(name => folder + "/" + name.replaceAll("\\", "/"))
  .filter(path => /\.(?:ts|mjs|js)$/.test(path) && !/(?:\.test\.ts$|\/__tests__\/|\.d\.ts$)/.test(path));

function literals(node, bindings) {
  if (ts.isStringLiteralLike(node)) return [node.text];
  if (ts.isIdentifier(node) && bindings.has(node.text)) return bindings.get(node.text);
  if (ts.isConditionalExpression(node)) return [...literals(node.whenTrue, bindings), ...literals(node.whenFalse, bindings)];
  if (ts.isArrayLiteralExpression(node)) return node.elements.flatMap(item => literals(item, bindings));
  if (ts.isTemplateExpression(node) && node.templateSpans.length === 1) {
    const [span] = node.templateSpans;
    return literals(span.expression, bindings).map(value => node.head.text + value + span.literal.text);
  }
  return [];
}

export function inventory() {
  const routes = new Map(), env = new Map();
  for (const path of [...files("src"), ...files("bin"), ...dev].sort()) {
    const text = read(path);
    const web = path.startsWith("src/adapters/web/");
    if (!web && !text.includes("env")) continue;
    const source = ts.createSourceFile(path, text, ts.ScriptTarget.Latest, true);
    const bindings = new Map();
    function scan(node) {
      if (ts.isVariableDeclaration(node) && ts.isIdentifier(node.name) && node.initializer) {
        bindings.set(node.name.text, literals(node.initializer, bindings));
      }
      if (ts.isForOfStatement(node) && ts.isVariableDeclarationList(node.initializer)) {
        const [decl] = node.initializer.declarations;
        bindings.set(decl.name.getText(source), literals(node.expression, bindings));
      }
      if (web && ts.isCallExpression(node) && ts.isPropertyAccessExpression(node.expression)
          && node.expression.expression.getText(source) === "app"
          && /^(?:get|post|put|delete|patch)$/.test(node.expression.name.text)) {
        const patterns = literals(node.arguments[0], bindings);
        assert.ok(patterns.length, "unresolved HTTP path in " + path);
        for (const pattern of patterns) {
          const key = node.expression.name.text.toUpperCase() + " " + pattern;
          assert.ok(!routes.has(key), "duplicate route " + key);
          routes.set(key, path);
        }
      }
      if ((ts.isElementAccessExpression(node) || ts.isPropertyAccessExpression(node))
          && /(?:^|\.)env$/.test(node.expression.getText(source))) {
        const keys = ts.isPropertyAccessExpression(node) ? [node.name.text] : literals(node.argumentExpression, bindings);
        assert.ok(keys.length, "unresolved environment key in " + path);
        for (const key of keys.filter(key => /^[A-Z][A-Z0-9_]+$/.test(key))) {
          if (!env.has(key)) env.set(key, new Set());
          env.get(key).add(path);
        }
      }
      ts.forEachChild(node, scan);
    }
    scan(source);
  }
  return { routes, env };
}

const descriptions = {
  ANATOMIA_AUGUR_DIR: "テスト提案を実行する Augur の場所。既定は ../Augur",
  ANATOMIA_BUILTIN_DOMAINS: "組み込みドメインの選択。all、none またはカンマ区切りの名前",
  ANATOMIA_CACHE_DIR: "LLM のファイルキャッシュ。Redis 未指定時に使用",
  ANATOMIA_CACHE_LOG: "キャッシュの参照と LLM の使用量を書き出す JSONL",
  ANATOMIA_CACHE_REDIS: "LLM キャッシュ用 Redis の URL",
  ANATOMIA_CACHE_REDIS_TTL: "LLM キャッシュを Redis に保持する秒数",
  ANATOMIA_CALLER: "CLI などの呼び出し元ラベル。未指定や形式不正は unknown",
  ANATOMIA_CLAUDE_BIN: "claude-cli 使用時の実行ファイル",
  ANATOMIA_COST_CALL_INPUT_TOKENS: "実測がない場合の1回当たりの入力トークン数。既定1500",
  ANATOMIA_COST_CALL_OUTPUT_TOKENS: "同じく出力トークン数。既定400",
  ANATOMIA_COST_INPUT_PER_MTOK: "入力100万トークン当たりの見積単価（米ドル）。既定5",
  ANATOMIA_COST_LOG: "サービス別の費用集計を保存するログ",
  ANATOMIA_COST_MODEL: "費用見積のモデル名。既定 claude-opus-4-8",
  ANATOMIA_COST_OUTPUT_PER_MTOK: "出力100万トークン当たりの見積単価（米ドル）。既定25",
  ANATOMIA_DISCORD_BOT_TOKEN: "Discord 添付を読む Bot 資格情報",
  ANATOMIA_EMBED_API_KEY: "埋め込み API の資格情報",
  ANATOMIA_EMBED_BASE_URL: "OpenAI 互換の埋め込み API。未指定時はローカルのハッシュ方式",
  ANATOMIA_EMBED_DIM: "埋め込みベクトルの次元数",
  ANATOMIA_EMBED_MODEL: "埋め込みモデル名",
  ANATOMIA_HOME: "登録情報と解析キャッシュの保存先",
  ANATOMIA_IDLE_SHUTDOWN_MS: "Web の無通信終了までのミリ秒。既定3時間、0以下で停止機能を無効化",
  ANATOMIA_INTEGRAL_JUDGE_MODEL: "integral の判定モデル。既定 sonnet",
  ANATOMIA_LINK_PROMOTE_STREAK: "仕様リンクの昇格に必要な連続回数。正整数、既定3",
  ANATOMIA_LLM_BACKEND: "anthropic、claude-cli または明示的なオフライン用 stub",
  ANATOMIA_LLM_MODEL: "カード蒸留に使うモデル ID またはロール",
  ANATOMIA_PLUGIN_DIR: "ドメイン定義を読む場所",
  ANATOMIA_REFACTORING_TASK_SINK: "承認済みリファクタリングタスクの発行先。memoria（既定）または cc",
  ANATOMIA_RESULT_CACHE_REDIS: "解析結果テキスト用 Redis の URL（redis または rediss）",
  ANATOMIA_RESULT_CACHE_TTL_SECONDS: "解析結果の Redis 保持秒数。正整数、既定3600",
  ANATOMIA_RETUNE_MODEL: "Web の提案生成モデル。既定 sonnet",
  ANATOMIA_SEARCH_MODEL: "準備済み Web 索引の検索モデル。既定 haiku",
  ANATOMIA_SESSION_ID: "キャッシュ計測のセッション識別子",
  ANATOMIA_SPEC_REPO: "measure が spec/ を探すリポジトリ",
  ANATOMIA_TELA_FONT: "Tela の等幅 TrueType フォントのパス",
  ANATOMIA_TELA_FONT_SIZE: "Tela の文字サイズ。8〜48の整数",
  ANATOMIA_TELA_SOURCE_BIN: "ローカルで起動する Tela ソースビューアのパス",
  ANATOMIA_VESTIGIUM: "0 で Vestigium による記録を停止",
  ANATOMIA_WEB_TOKEN: "Web の変更要求に必要な Bearer 値。非ループバック待受時は必須",
  ANTHROPIC_API_KEY: "Anthropic SDK の資格情報。バックエンド未指定時は選択にも使用",
  AUGUR_CONTRACT_LOG_RETENTION_DAYS: "Web の契約ログ保持日数。0以上の整数、既定7",
  CONCORDIA_COST_ONESHOT_QUEUE: "費用通知失敗時に追記する JSONL",
  CONCORDIA_HOST: "費用通知先 URL 未指定時のホスト。既定 127.0.0.1",
  CONCORDIA_PORT: "費用通知先 URL 未指定時のポート。既定11111",
  CONCORDIA_TASK_WORKFLOW_URL: "cc 選択時のタスク発行 URL",
  CONCORDIA_URL: "プロジェクトコードの取得先と費用通知の基点 URL",
  EXCUBITOR_SERVICE_VERSION: "`/api/health` が返す版。前後の空白を除いて空なら unknown",
  MEMORIA_TASK_URL: "memoria 選択時のタスク発行 URL",
  NODE_ENV: "test で Vestigium とクラッシュ記録を停止",
  RETUNE_HALT_AFTER: "人間の判断を求めるまでの自動反復数。既定2",
  RETUNE_LARGE_PERCENTILE: "retune で大きいノードを分ける分位点",
  RETUNE_MAX_MODULES_PER_DOMAIN: "分割判断に使うドメイン別モジュール数の上限。既定6",
  RETUNE_MIN_NODES_PER_MODULE: "統合判断に使うモジュール別ノード数の下限。既定3",
  RETUNE_PROJECT: "retune の成果物のプロジェクト ID。既定 anatomia",
  RETUNE_REPO: "retune が書き換えるリポジトリ。既定は作業ディレクトリ",
  VESTIGIUM_LOGS_DIR: "要求記録の集計と契約ログの保存ディレクトリ",
  VESTIGIUM_RETENTION_DAYS: "Vestigium の保持日数。既定14",
  VITEST: "true でテスト時の Vestigium とクラッシュ記録を停止",
};

function section(path, rows, write) {
  const begin = "<!-- begin scripts/native/entry-inventory.mjs -->";
  const end = "<!-- end scripts/native/entry-inventory.mjs -->";
  const text = read(path);
  const parts = text.split(begin);
  assert.equal(parts.length, 2, path);
  const tail = parts[1].split(end);
  assert.equal(tail.length, 2, path);
  const generated = parts[0] + [begin, ...rows, end].join("\n") + tail[1];
  if (write) writeFileSync(join(root, path), generated);
  else assert.ok(text === generated, path + " inventory differs, run node scripts/native/entry-inventory.mjs --write");
}

export function ledgers(calls, write = false) {
  const { routes, env } = inventory();
  const statuses = new Map();
  for (const { method, path, response } of calls) {
    const key = method + " " + path;
    if (!statuses.has(key)) statuses.set(key, new Set());
    statuses.get(key).add(response.status);
  }
  assert.deepEqual([...statuses.keys()].sort(), [...routes.keys()].sort());
  assert.deepEqual([...env.keys()].sort(), Object.keys(descriptions).sort());
  const code = value => String.fromCharCode(96) + value + String.fromCharCode(96);
  section("spec/interface/web.md", [
    "| メソッド | パス | 実測した HTTP 状態 | 定義元（src/adapters/web/） |",
    "|---|---|---|---|",
    ...[...routes.keys()].sort().map(key => {
      const [method, path] = key.split(" ");
      const source = routes.get(key).slice("src/adapters/web/".length);
      return "| " + [method, code(path), [...statuses.get(key)].sort().join(", "), code(source)].join(" | ") + " |";
    }),
  ], write);
  section("spec/setup/environment.md", [
    "| 変数 | 動作 | 参照元 |",
    "|---|---|---|",
    ...[...env.keys()].sort().map(key =>
      "| " + [code(key), descriptions[key], [...env.get(key)].map(code).join("、")].join(" | ") + " |"),
  ], write);
  console.log(routes.size, "routes,", env.size, "environment keys");
}

if (process.argv[1] && resolve(process.argv[1]) === import.meta.filename) {
  assert.ok(process.argv.length === 3 && ["--check", "--write"].includes(process.argv[2]));
  ledgers(JSON.parse(read("native/tests/golden/web/routes.json")).calls, process.argv[2] === "--write");
}
