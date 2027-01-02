// Run after npm run build. The mounted Hono route works on a real registry and real files. The
// plans come from a scripted runner, and from real child processes for the CLI transport.
import assert from "node:assert/strict";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { Hono } from "hono";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
const check = args.length === 1 && args[0] === "--check";
const processReference = args.length === 2 && args[0] === "--process-reference" ? resolve(args[1]) : null;
assert.ok(!args.length || check || processReference, "usage: 10-test-suggestions.mjs [--check|--process-reference <file>]");
const root = resolve(import.meta.dirname, "../../..");
for (const key of Object.keys(process.env)) if (/^(ANATOMIA_|ANTHROPIC_|VESTIGIUM_)/.test(key)) delete process.env[key];
process.env.ANATOMIA_VESTIGIUM = "0";
process.env.ANATOMIA_LLM_BACKEND = "stub";
const { ProjectManager } = await import("../../../dist/project/manager.js");
const { webContextSourceFrom } = await import("../../../dist/adapters/web/context.js");
const { mountTestSuggestionRoutes } = await import("../../../dist/adapters/web/routes/test-suggestions.js");
const { requestAugurPlan } = await import("../../../dist/adapters/augur.js");
const { materializeTransaction } = await import("../../../dist/knowledge/log.js");
const { canonicalJson } = await import("../../../dist/knowledge/canonical-json.js");

const domain = (name, folder) => JSON.stringify({ name, description: name + " の説明", presetRules: [], templateRules: [], membership: [{ pathPattern: `(^|/)src/${folder}/` }] }, null, 2) + "\n";
const sources = {
  "src/cart/cart.ts": "export class Cart {\n  itemCount: number = 0;\n  owner;\n  add(item: string, count: number) { this.itemCount += count; return item; }\n}\nexport function total(prices: number[]) { return prices.length; }\n",
  "src/auth/login.ts": "export async function login(userToken: string) { return userToken; }\nexport function phase(state: string) { return state; }\n",
  "src/ui/MenuScreen.tsx": "export function MenuScreen() { return <main>{label()}</main>; }\nexport function label() { return \"menu\"; }\n",
  "src/native/pool.cpp": "int take(int size) { return size; }\n",
  "spec/domains/cart.domain.json": domain("cart", "cart"),
  "spec/domains/auth.domain.json": domain("auth", "auth"),
  "spec/domains/Menu.domain.json": domain("Menu", "ui"),
  "spec/domains/pool.domain.json": domain("pool", "native"),
  "spec/domains/empty.domain.json": domain("empty", "nothing"),
};
// Approved ownership: "screens" is derived from the screen file, "money" is declared, and
// "tokens" says no in spite of nothing pointing at it. "ghost" owns code nobody detects.
const node = (id, kind, extra = {}, data) => ({ op: "upsert-node", record: { id, kind, revision: { sourceRevision: "git:a", contentFingerprint: "sha256:a", ...extra }, ...(data ? { data } : {}) } });
const owns = (from, to) => ({ op: "upsert-edge", record: { id: `domain-owns-code:${from}->${to}`, kind: "domain-owns-code", from, to } });
const knowledge = anchors => canonicalJson(materializeTransaction({
  transactionId: "tx:1", analysisSnapshotId: "analysis:a", origin: "human-approval",
  sourceRevisions: { code: { gitHead: "git:a", contentFingerprint: "sha256:a" }, spec: "sha256:a", trace: null },
  provenance: { approval: { kind: "human", reviewRef: "PR-1" }, generatorSchema: 1, proposalIds: [] },
  operations: [
    node("screens", "domain"), node("money", "domain", {}, { uxCritical: true }), node("tokens", "domain", {}, { uxCritical: false }), node("ghost", "domain", {}, { uxCritical: true }),
    node("code:menu", "code-symbol", { contentFingerprint: "anchor:" + anchors.MenuScreen, sourcePath: "src/ui/MenuScreen.tsx" }),
    node("code:total", "code-symbol", { contentFingerprint: "anchor:" + anchors.total, sourcePath: "src/cart/cart.ts" }),
    node("code:login", "code-symbol", { contentFingerprint: "anchor:" + anchors.login, sourcePath: "src/auth/login.ts" }),
    node("code:ghost", "code-symbol", { contentFingerprint: "anchor:none" }),
    owns("screens", "code:menu"), owns("money", "code:total"), owns("tokens", "code:login"), owns("ghost", "code:ghost"),
  ],
}, null)) + "\n";

const PLAN = { summary: "まとめ", testPlan: { suggestions: [{ id: "test-001", title: "かごの件数" }] }, fixPolicy: { strategy: "test_first" }, evidence: [{ id: "ev-001" }], extra: 1 };
const done = payload => ({ ok: true, stdout: typeof payload === "string" ? payload : JSON.stringify(payload), stderr: "", exitCode: 0 });
const objective = { kind: "bug_fix", description: "かごが増えすぎる" };
const policy = (domain, extra = {}) => ({ domain, priority: "high", ...extra });

function bodies() {
  const focus = value => ({ objective, focusedTesting: value });
  const focused = (...domains) => focus({ domains });
  return [
    "", "{", "null", "[]", "3", "{}", { objective: null }, { objective: "text" }, { objective: { kind: "other", description: "a" } }, { objective: { kind: 3, description: " 調べる " } },
    { objective: { kind: "refactor" } }, { objective: { ...objective, description: " " } }, { objective: { ...objective, description: 4 } }, { objective: { ...objective, desiredOutcome: " 直る " } },
    { objective: { ...objective, desiredOutcome: " " } }, { objective: { ...objective, desiredOutcome: 1 } },
    ...["new_feature", "regression", "performance", "stability", "security", "unknown"].map(kind => ({ objective: { kind, description: "a" } })),
    ...[null, "text", {}, { changedFiles: "a.ts" }, { changedFiles: [] }, { changedFiles: [" a.ts ", "", 4, null, "b.ts"] }, { diff: " " }, { diff: 5 }, { diff: " +a\n" },
      { diff: "+a", changedFiles: ["a.ts"] }, { changedFiles: ["", ...Array.from({ length: 24 }, (_, i) => `f${i}.ts`)] }].map(change => ({ objective, change })),
    ...[null, 1, "x", [], {}, { domains: null }, { domains: {} }, { domains: [] }, { domains: Array.from({ length: 21 }, () => ({})) }].map(focus),
    focused(null), focused([]), focused({}), focused({ domain: " " }), focused({ domain: 3 }), focused({ domain: "cart" }), focused(policy("cart", { priority: "urgent" })), focused(policy("cart", { priority: 1 })),
    focused(policy("cart"), policy(" cart ")), focused(policy("cart", { rationale: "" })), focused(policy("cart", { rationale: null })), focused(policy("cart", { rationale: " 大事 " })),
    ...["x", {}, null, [""], [1], ["speed"], ["boundary", "speed", ""]].map(risks => focused(policy("cart", { risks }))),
    focused(policy("cart", { risks: ["contract", " boundary ", "contract"] })), focused(policy("cart", { risks: [] })),
    ...["x", {}, null, [3], [{}], [{ pattern: " " }], [{ pattern: "a" }], [{ pattern: "a", priority: "no" }], Array.from({ length: 51 }, () => ({ pattern: "a", priority: "low" }))].map(variables => focused(policy("cart", { variables }))),
    focused(policy("cart", { variables: [{ pattern: "COUNT", priority: "critical" }, { pattern: "item", priority: "low" }, { pattern: "own", priority: "medium" }] })),
    focused(policy("cart", { variables: [{ pattern: "nothing", priority: "low" }] })), focused(policy("unknown")), focused(policy("empty")),
    focused(policy("pool", { priority: "critical" }), policy("auth", { priority: "low" }), policy("cart", { priority: "medium" })),
    focused(policy("Menu", { priority: "critical" }), policy("cart", { variables: [{ pattern: "count", priority: "low" }] })),
    focused(policy("pool"), policy("Menu"), policy("auth"), policy("cart")),
  ].map(body => typeof body === "string" ? body : JSON.stringify(body));
}

const plans = [
  done({}), done({ summary: null, testPlan: null, fixPolicy: null, evidence: null }), done({ summary: 3, testPlan: "x", evidence: "y" }), done({ testPlan: { suggestions: "z" } }),
  done("null"), done("[1]"), done("4"), done("not json " + "あ".repeat(600)), done(""),
  { ok: false, stdout: "out", stderr: " err\n", exitCode: 1 }, { ok: false, stdout: " out ", stderr: " ", exitCode: 2 }, { ok: false, stdout: "", stderr: "", exitCode: null },
];

// Fake checkouts. Each one is the text of bin/augur.mjs, or null for a missing file.
const input = "let text = \"\"; for await (const chunk of process.stdin) text += chunk;\n";
const clis = {
  echo: input + "process.stdout.write(JSON.stringify({ args: process.argv.slice(2), request: JSON.parse(text) }));\n",
  usage: input + "process.stderr.write(\"objective is required\\n\"); process.exitCode = 1;\n",
  internal: input + "process.stdout.write(\"壊れた\\n\"); process.exitCode = 2;\n",
  silent: input + "process.exitCode = 3;\n",
  text: input + "process.stdout.write(\"計画\".repeat(400));\n",
  list: input + "process.stdout.write(\"[]\");\n",
  warned: input + "process.stderr.write(\"warning\"); process.stdout.write(\"{\\\"summary\\\":\\\"ok\\\"}\");\n",
  killed: input + "process.kill(process.pid, \"SIGKILL\"); await new Promise(() => setInterval(() => {}, 1000));\n",
  missing: null,
};

const write = (path, text) => { mkdirSync(dirname(path), { recursive: true }); writeFileSync(path, text); };

async function processes(base) {
  const cases = [];
  for (const [name, script] of Object.entries(clis)) {
    if (script !== null) write(`${name}/bin/augur.mjs`, script);
    const request = { objective: { description: "計画 " + name }, blank: null };
    const result = await requestAugurPlan(request, { env: { ANATOMIA_AUGUR_DIR: ` ${name} ` } })
      .then(value => ({ value }), error => ({ error: { name: error.name, message: error.message.replaceAll(base, "<CASE>"),
        ...(error.augurDir !== undefined ? { augurDir: error.augurDir.replaceAll(base, "<CASE>") } : { detail: error.detail, exitCode: error.exitCode }) } }));
    cases.push({ name, script, request, ...result });
  }
  return cases;
}

async function routes(base) {
  const registry = { version: 1, selected: "plain", projects: ["plain", "ux", "moved", "broken"].map(id => ({ id, name: id.toUpperCase(), rootPath: id, addedAt: "2026-01-02T03:04:05.000Z",
    ...(id === "moved" ? { knowledgeWriteRoot: "notes" } : {}) })) };
  const inputs = { "home/projects.json": JSON.stringify(registry) };
  for (const { id } of registry.projects) for (const [path, text] of Object.entries(sources)) inputs[`${id}/${path}`] = text;
  for (const [path, text] of Object.entries(inputs)) write(path, text);
  let manager = await ProjectManager.load({ homeDir: "home" });
  const context = await manager.getContext("plain");
  const anchors = Object.fromEntries(context.functions.map(fn => [fn.name, fn.id]));
  for (const name of ["MenuScreen", "total", "login"]) assert.ok(anchors[name], name);
  Object.assign(inputs, { "ux/spec/data/domain-map/ux.knowledge.jsonl": knowledge(anchors), "notes/data/domain-map/moved.knowledge.jsonl": knowledge(anchors), "broken/spec/data/domain-map/broken.knowledge.jsonl": "{\n" });
  for (const [path, text] of Object.entries(inputs)) write(path, text);
  manager = await ProjectManager.load({ homeDir: "home" });
  const single = webContextSourceFrom(await manager.getContext("plain"));
  const steps = [];
  async function run(id, body, plan = done(PLAN)) {
    const app = new Hono();
    const sent = [];
    mountTestSuggestionRoutes(app, id === "single" ? single : webContextSourceFrom(manager), plan === null ? undefined : async (cli, request) => {
      assert.equal(cli, "");
      sent.push(JSON.stringify(request));
      return plan;
    });
    const quiet = console.error;
    console.error = () => {};
    const response = await app.request(`/api/projects/${id}/test-suggestions`, { method: "POST", body });
    console.error = quiet;
    steps.push({ id, body, plan, sent, status: response.status, type: response.headers.get("content-type"), text: (await response.text()).replaceAll(dirname(base) + "/Augur", "<AUGUR>").replaceAll(base, "<CASE>") });
  }
  const simple = JSON.stringify({ objective });
  for (const body of ["{", "null", simple]) await run("none", body);
  for (const body of bodies()) await run("plain", body);
  for (const body of bodies().filter(body => body.includes("focusedTesting") || body === simple || body === "null")) await run("ux", body);
  for (const id of ["ux", "moved", "broken", "single"]) await run(id, simple);
  await run("single", JSON.stringify({ objective, focusedTesting: { domains: [policy("cart")] } }));
  await run("broken", JSON.stringify({ objective, focusedTesting: { domains: [policy("cart")] } }));
  for (const plan of [...plans, null]) await run("plain", simple, plan);
  assert.ok(steps.some(step => step.text.includes("必須追加: Menu, cart")) && steps.some(step => step.text.includes("引き上げ")));
  return { inputs, steps };
}

const previous = process.cwd();
// One extra level, because the default checkout is a sibling of the working directory.
const base = join(mkdtempSync(join(tmpdir(), "anatomia-augur-")), "work");
// A stale summary refreshes in the background, still with relative paths. Leave only after that.
process.on("exit", () => {
  process.chdir(previous);
  rmSync(dirname(base), { recursive: true, force: true });
});
mkdirSync(base);
process.chdir(base);
const processCases = await processes(base);
if (processReference) {
  writeFileSync(processReference, JSON.stringify(processCases, null, 1) + "\n", { flag: "wx" });
  console.log(processCases.length, "Augur process cases");
} else {
  const output = { processes: processCases, routes: await routes(base) };
  const text = JSON.stringify(output, null, 1) + "\n";
  const target = join(root, "native/tests/golden/10/test-suggestions.json");
  if (check) assert.equal(readFileSync(target, "utf8"), text);
  else {
    assert.ok(existsSync(dirname(target)));
    writeFileSync(target, text);
  }
  console.log(processCases.length, "Augur processes,", output.routes.steps.length, "test suggestion requests");
}
