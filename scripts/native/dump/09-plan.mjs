// Record the planner of the compiled Node version over two small repositories. The golden file
// carries the repositories themselves, so the C++ test analyzes the same bytes. The answers of
// the language model are written here. No model is asked.
import assert from "node:assert/strict";
import { mkdir, mkdtemp, readFile, realpath, rm, utimes, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { analyze } from "../../../dist/core.js";
import { canonicalJson } from "../../../dist/knowledge/canonical-json.js";
import { materializeTransaction } from "../../../dist/knowledge/log.js";
import { changedAnchors, isTestFilePath, productionChanged } from "../../../dist/supply/gates/types.js";
import { planConformanceGate } from "../../../dist/supply/gates/plan_conformance.js";
import { buildPlan } from "../../../dist/supply/plan/build.js";
import { collectAllCandidates, repoRelative } from "../../../dist/supply/plan/collect.js";
import { evaluatePlanConformance, matchesPlannedPath } from "../../../dist/supply/plan/conformance.js";
import { buildDecomposePrompt, parseDecomposition } from "../../../dist/supply/plan/decompose-llm.js";
import { formatPlanOkf } from "../../../dist/supply/plan/format-okf.js";
import { formatPlan } from "../../../dist/supply/plan/format.js";
import { fromHits } from "../../../dist/supply/plan/hints.js";
import { buildPlanLayerWarnings, itemLayer } from "../../../dist/supply/plan/layer-warnings.js";
import { isAccessorName, isPublicApiName } from "../../../dist/supply/plan/public-api.js";
import { latestPlanFile, loadPlan, planFilePath, planHash, savePlan } from "../../../dist/supply/plan/store.js";
import { hasKnowledgeLog, knowledgeLogPathFor, resolveUxCriticalDomainNames } from "../../../dist/supply/plan/ux-critical-bridge.js";

const target = fileURLToPath(new URL("../../../native/tests/golden/09/plan.json", import.meta.url));
const check = process.argv.includes("--check");

const domain = (name, description, membership, extra = {}) => JSON.stringify({
  name, description, presetRules: [], templateRules: [], membership, cardTemplate: "Summarise " + name, ...extra,
}, null, 2) + "\n";
const path = pathPattern => ({ pathPattern });

const repos = {
  shop: {
    ".anatomia/layers.json": JSON.stringify({
      layers: [
        { glob: "src/ui/**", layer: "presentation" }, { glob: "src/order/**", layer: "domain" },
        { glob: "src/store/**", layer: "infrastructure" },
      ],
      mergeCouplingThreshold: 0.7,
    }),
    "spec/domains/order.domain.json": domain("order", "注文を受け付けて合計金額を計算する",
      [path("(^|/)src/order/[^/]+$"), { namePattern: "^total" }]),
    "spec/domains/screen.domain.json": domain("screen", "注文の画面を表示する", [path("(^|/)src/ui/[^/]+$")]),
    "spec/domains/storage.domain.json": domain("storage", "Save the order table to disk", [path("(^|/)src/store/")]),
    "spec/domains/empty.domain.json": domain("empty", "まだ誰も実装していない配送", [path("^src/delivery/")]),
    "spec/domains/policy.domain.json": domain("policy", "注文の規則", [path("^src/")], { role: "policy" }),
    "src/order/total.ts": `import { loadOrder } from "../store/table.js";
export interface OrderLine { price: number; count: number }
export interface OrderTotal { sum: number }
export class OrderBook { get(): number { return 1; } addLine(line: OrderLine): number { return totalOf([line]); } }
export function totalOf(lines: OrderLine[]): number { return lines.reduce((sum, line) => sum + lineTotal(line), 0); }
export function lineTotal(line: OrderLine): number { return line.price * line.count; }
export function size(): number { return 0; }
export function _hidden(): number { return size(); }
export function acceptOrder(id: string): number { return totalOf(loadOrder(id)); }
`,
    "src/order/__tests__/total.test.ts": `import { totalOf } from "../total.js";
export function checkOrderTotal(): boolean { return totalOf([]) === 0; }
`,
    "src/ui/screen.tsx": `import { acceptOrder } from "../order/total.js";
export function OrderScreen() { return <button onClick={() => acceptOrder("1")}>注文</button>; }
export function renderTotal(value: number): string { return "合計 " + value; }
`,
    "src/store/table.ts": `import type { OrderLine } from "../order/total.js";
export type TableName = "orders";
export interface OrderTable { rows: OrderLine[] }
export function loadOrder(id: string): OrderLine[] { return readTable("orders", id).rows; }
export function saveOrder(id: string, lines: OrderLine[]): void { readTable("orders", id).rows = lines; }
function readTable(name: TableName, id: string): OrderTable { return { rows: [] }; }
`,
    "src/util/order_total_cache.ts": "export function orderTotalCache(): number { return 0; }\n",
  },
  kitchen: {
    "src/recipe.cpp": `struct Recipe { int steps; };
struct Order { int table; };
int cook(const Recipe& recipe) { return recipe.steps; }
int serve_order(const Order& order) { return cook(Recipe{order.table}); }
`,
  },
};

// One pattern that does not compile stops the detection of the whole repository.
repos.damaged = {
  "spec/domains/bread.domain.json": domain("bread", "パンを焼く", [path("(broken"), path("^src/")]),
  "src/bread.ts": "export interface Loaf { grams: number }\nexport function bakeBread(): Loaf { return { grams: 400 }; }\n",
};

const item = (id, repo, name, more = {}) => ({
  id, dependsOn: [], repo, domain: name, status: "existing", responsibility: name + " の仕事",
  plannedPaths: [], neededTypes: [], ...more,
});
const reply = (items, more = {}) => JSON.stringify({ items, unresolved: [], questions: [], ...more });
const answers = {
  layered: "はい、分けました。\n```json\n" + reply([
    item("1", "shop", "storage", { dependsOn: ["2", "9"], plannedPaths: ["src/store/table.ts"],
      responsibility: "注文の合計を保存する order total cache", neededTypes: ["OrderTotal", " "] }),
    item("2", "shop", "screen", { dependsOn: ["3"], plannedPaths: ["src/ui/total.tsx", "src/ui/screen.tsx"] }),
    item("3", "shop", "order", { dependsOn: ["1", "4", "3"], plannedPaths: ["src/order/total.ts"] }),
    item("4", "shop", "shipping", { status: "new", plannedPaths: ["src/order/a.ts", "src/ui/b.ts"],
      newDomain: { name: "shipping", description: "配送の手配", membership: [path("^src/shipping/"), {}, path("")] } }),
    item("1", "shop", "order", { responsibility: "" }),
  ], { unresolved: [{ repo: "shop", subject: "請求", reason: "該当なし" }, { subject: "返品" }, {}, 1],
    questions: ["税率は？", "", 3] }) + "\n```",
  unknown: reply([item("a", "bakery", "bread"), item("b", "shop", "ghost"),
    item("c", "kitchen", "stove", { status: "new" }), { repo: "shop" }, null, item(5, "shop", "order")]),
  bread: reply([item("1", "damaged", "bread", { responsibility: "パンを焼く bake bread" })]),
  repeated: reply([item("1", "shop", "storage", { responsibility: "order total cache", neededTypes: ["OrderTotal"] })]),
  none: reply([]),
  prose: "分けられませんでした。" + "あ".repeat(220),
  broken: "{ items: [ }" + "x".repeat(210),
  array: "[{\"items\": []}, {}]",
  emptyItems: JSON.stringify({ items: {}, unresolved: [{ repo: 1, subject: "何か", reason: 2 }], questions: "x" }),
};

const hit = (project, score, coreDomain, name = coreDomain ?? "x") => ({
  project, kind: "core-domain", name, aliases: [], coreDomain, programDomains: [], paths: [], spec: null,
  links: [], description: "", score, matched: [],
});
const hintHits = {
  landing: [hit("shop", 9, "empty"), hit("shop", 8, "order"), hit("gone", 7, "lost"), hit("shop", 0.1, "screen")],
  many: ["a", "b", "c", "d"].flatMap((project, at) => [hit(project, 5 - at, "one"), hit(project, 5 - at, "two"),
    hit(project, 5 - at, null, "file")]),
  zero: [],
};

const cases = [
  { name: "deterministic", task: "注文の合計金額を画面に表示する", repos: ["shop"], noLlm: true },
  { name: "two repositories", task: "save the order total", repos: ["shop", "kitchen"], noLlm: true, ux: { shop: ["storage"] } },
  { name: "nothing matches", task: "zzz qqq", repos: ["shop", "kitchen"], noLlm: true },
  { name: "no candidates", task: "料理を出す", repos: ["kitchen"] },
  { name: "no repositories", task: "注文", repos: [], noLlm: true, hints: "zero" },
  { name: "layered answer", task: "注文の合計を保存して画面に出す", repos: ["shop"], answer: "layered", ux: { shop: ["screen", "order"] } },
  { name: "unknown names", task: "注文を料理へ渡す", repos: ["shop", "kitchen"], answer: "unknown" },
  ...["none", "prose", "broken", "array", "emptyItems"].map(answer => (
    { name: "answer " + answer, task: "注文の合計を計算する", repos: ["shop"], answer })),
  { name: "existing work", task: "evict the order total cache, checkOrderTotal", repos: ["shop"], answer: "repeated" },
  { name: "damaged pattern", task: "パンを焼く", repos: ["damaged"], answer: "bread" },
  { name: "client fails", task: "注文の合計を計算する", repos: ["shop"], failure: "claude timed out after 60000ms" },
  { name: "hinted landing", task: "配送の注文を受け付ける", repos: ["shop"], noLlm: true, hints: "landing" },
  { name: "unmatched hints", task: "  注文\n| 表 |  ", repos: ["shop"], answer: "layered", hints: "many" },
];

const now = () => new Date("2026-09-05T01:02:03.004Z");
const errorOf = async action => {
  try { await action(); } catch (error) { return error.message; }
  throw new Error("expected a Node diagnostic");
};

async function writeTree(root, files) {
  for (const [rel, text] of Object.entries(files)) {
    await mkdir(dirname(join(root, rel)), { recursive: true });
    await writeFile(join(root, rel), text);
  }
}

async function plans(analyzed) {
  const out = [];
  for (const row of cases) {
    const chosen = row.repos.map(id => analyzed[id]);
    const prompts = [];
    const llm = async prompt => {
      prompts.push(prompt);
      if (row.failure) throw new Error(row.failure);
      return answers[row.answer];
    };
    const plan = await buildPlan(row.task, chosen, {
      noLlm: row.noLlm, now, llm: { llm }, uxCriticalDomains: row.ux,
      ...(row.hints ? { mapHints: fromHits(row.task, hintHits[row.hints], ["索引の注記"]) } : {}),
    });
    out.push({ ...row, prompts, plan, markdown: formatPlan(plan), okf: formatPlanOkf(plan) });
  }
  return out;
}

function parses(candidates) {
  return Object.entries(answers).map(([name, answer]) => {
    try { return { name, result: parseDecomposition(answer, candidates) }; }
    catch (error) { return { name, error: error.message }; }
  });
}

function conformance(built) {
  const layered = built.find(row => row.name === "layered answer").plan;
  const both = built.find(row => row.name === "two repositories").plan;
  const glob = structuredClone(layered);
  glob.items[0].plannedPaths = ["./src/store/**", "/docs/*.md", "", "a+b/"];
  const paths = ["src/store/table.ts", "./src/ui/screen.tsx", "/src/order/total.ts", "src\\store\\x.ts", "README.md",
    "README.md", "docs/a.md", "docs/a/b.md", "a+b/c", "spec/domains/shipping.domain.json", "spec/domains/order.domain.json",
    "spec/domains/other.domain.json", "Ｚ.ts", "😀.ts"];
  const rows = [];
  for (const [name, plan, changed, repo] of [
    ["all", layered, paths], ["glob", glob, paths], ["clean", layered, ["src/order/total.ts", "spec/domains/shipping.domain.json"]],
    ["empty", layered, []], ["one of two", both, paths, "shop"], ["other of two", both, paths, "kitchen"],
    ["repository missing", both, paths], ["repository unknown", both, paths, "bakery"],
  ]) {
    const options = repo === undefined ? {} : { repo };
    const row = { name, plan, changed, repo: repo ?? null };
    try {
      row.result = evaluatePlanConformance(plan, changed, options);
      row.gate = planConformanceGate(plan, changed, options);
    } catch (error) { row.error = error.message; }
    rows.push(row);
  }
  return rows;
}

// Every rejection of a stored plan: one edit at a time to a plan that loads.
const edits = [
  [["version"], "domain-plan/0"], [["task"], 1], [["taskHash"], "ABC"], [["generatedAt"], null], [["repos"], ["shop", 1]],
  [["questions"], {}], [["notes"], null], [["storedForRepo"], "bakery"], [["storedForRepo"], "shop"], [["source"], "guess"],
  [["items"], {}], [["items", 0, "id"], ""], [["items", 0, "id"], "shop/screen"], [["items", 0, "dependsOn"], ["ghost"]],
  [["items", 0, "uxCritical"], "yes"], [["items", 0, "repo"], "bakery"], [["items", 0, "status"], "old"],
  [["items", 0, "layer"], 1], [["items", 0, "layer"], null], [["items", 0, "dataDefs"], [{ kind: "class", name: "a", path: "b" }]],
  [["items", 0, "duplicates"], [{ name: "a", path: "b", score: "1" }]], [["items", 0, "exemplar"], {}],
  [["items", 0, "exemplar"], null], [["items", 0, "newDomain"], { name: "a", description: "b", membership: [{}] }],
  [["items", 0, "newDomain"], { name: "a", description: "b", membership: [path("^x")] }], [["items", 0, "ownedPathPatterns"], "x"],
  [["items", 0, "neededTypes"], [1]], [["unresolved"], [{}]], [["layerWarnings"], [{}]],
  [["layerWarnings"], [{ fromItemId: "x", toItemId: "y", fromLayer: "a", toLayer: "b", reason: "c" }]], [["extra"], 1],
];

async function stored(root, plan) {
  const repo = join(root, "stored");
  const saved = await savePlan(plan, [{ id: "shop", repoPath: repo }, { id: "bakery", repoPath: repo }]);
  const file = planFilePath(repo, plan.taskHash);
  const text = await readFile(file, "utf8");
  const rows = [];
  for (const [at, value] of edits) {
    const copy = JSON.parse(text);
    const last = at.at(-1);
    at.slice(0, -1).reduce((node, key) => node[key], copy)[last] = value;
    await writeFile(join(repo, "edited.json"), JSON.stringify(copy));
    let error = null;
    try { await loadPlan(join(repo, "edited.json")); } catch (failure) { error = failure.message; }
    rows.push({ at, value, error });
  }
  await writeFile(join(repo, "edited.json"), "{");
  const invalid = await errorOf(() => loadPlan(join(repo, "edited.json")));
  const latest = [await latestPlanFile(join(root, "nowhere"))];
  const dir = dirname(file);
  for (const [name, seconds] of [["b.json", 2000], ["a.json", 2000], ["old.json", 1000], ["new.txt", 3000]]) {
    await writeFile(join(dir, name), "{}");
    await utimes(join(dir, name), seconds, seconds);
  }
  await utimes(file, 1500, 1500);
  latest.push(await latestPlanFile(repo));
  return { saved, text, edits: rows, invalid, latest,
    hashes: [["注文", ["b", "a"]], [" 注文\n", ["a", "b"]], ["", []]].map(([task, ids]) => ({ task, ids, hash: planHash(task, ids) })),
    badHash: await errorOf(async () => planFilePath(repo, "../x")) };
}

function warnings(plan) {
  const configs = {
    builtin: JSON.parse(repos.shop[".anatomia/layers.json"]),
    ordered: { layers: [{ glob: "src/store/**", layer: "store" }, { glob: "src/ui/**", layer: "ui" },
      { glob: "src/order/**", layer: "order" }], mergeCouplingThreshold: 0.5, order: ["order", "store", "ui"] },
    allowed: { layers: [{ glob: "src/store/**", layer: "store" }, { glob: "src/ui/**", layer: "ui" },
      { glob: "src/order/**", layer: "order" }], mergeCouplingThreshold: 0.5,
    allow: { store: ["order"], ui: ["store"], order: [] } },
  };
  const items = structuredClone(plan.items);
  items[0].dependsOn.push("shop/ghost");
  return { items, cases: Object.entries(configs).map(([name, config]) => ({
    name, config, layers: items.map(entry => itemLayer(config, entry)), ...buildPlanLayerWarnings(items, config) })) };
}

async function critical(root, shop) {
  const owner = "shop:order";
  const symbolOf = name => shop.ctx.functions.find(fn => fn.name === name).id;
  const node = (id, kind, more = {}) => ({ op: "upsert-node", record: {
    id, kind, revision: { sourceRevision: "r", contentFingerprint: "f", ...more.revision }, ...(more.data ? { data: more.data } : {}) } });
  const owns = (from, to) => ({ op: "upsert-edge", record: { id: `domain-owns-code:${from}->${to}`, kind: "domain-owns-code", from, to } });
  const log = canonicalJson(materializeTransaction({
    transactionId: "t1", analysisSnapshotId: "s1", sourceRevisions: {}, origin: "human-approval",
    operations: [
      node(owner, "domain"), node("shop:screen", "domain"), node("shop:storage", "domain", { data: { uxCritical: true } }),
      node("code:total", "code-symbol", { revision: { contentFingerprint: "anchor:" + symbolOf("totalOf"), sourcePath: "src/order/total.ts" } }),
      node("code:screen", "code-symbol", { revision: { contentFingerprint: "anchor:" + symbolOf("OrderScreen"), sourcePath: "src/ui/screen.tsx" } }),
      node("code:save", "code-symbol", { revision: { contentFingerprint: "anchor:" + symbolOf("saveOrder") } }),
      owns(owner, "code:total"), owns("shop:screen", "code:screen"), owns("shop:storage", "code:save"),
    ],
    provenance: { proposalIds: [], approval: { kind: "human", reviewRef: null }, generatorSchema: 1 },
  }, null)) + "\n";
  const detections = shop.ctx.domains.map(row => ({ domain: row.domain, implementors: row.implementors }));
  const surfaces = [null, { entryCodeSymbolIds: [symbolOf("totalOf")], screenFiles: [] },
    { entryCodeSymbolIds: ["code:screen"], screenFiles: ["src\\order\\total.ts"] }];
  const file = knowledgeLogPathFor(shop.repoPath, "shop");
  const input = { repoPath: shop.repoPath, projectId: "shop", detections };
  const before = [await hasKnowledgeLog(shop.repoPath, "shop"), await resolveUxCriticalDomainNames(input)];
  await mkdir(dirname(file), { recursive: true });
  await writeFile(file, log);
  const names = [];
  for (const surface of surfaces) names.push(await resolveUxCriticalDomainNames({ ...input, ...(surface ? { surface } : {}) }));
  await writeFile(file, "{}\n");
  return { log, before, after: await hasKnowledgeLog(shop.repoPath, "shop"), surfaces, names,
    paths: [file, knowledgeLogPathFor("/repo/src", "shop", "/repo/knowledge")],
    error: await errorOf(() => resolveUxCriticalDomainNames(input)) };
}

function names() {
  const words = ["", " size ", "~Widget", "operator==", "operator new", "Operator", "operators", "get_size", "set_Value", "getSize",
    "GET_COUNT", "_x", "isEmpty", "begin", "beginFrame", "get_", "get_get_size", "operator", "OPERATOR+", "operator_x", "日本"];
  const paths = ["a/__tests__/b.ts", "__tests__", "x__tests__/a", "a\\__TESTS__\\b", "a.test.ts", "a.spec.", "a.test.b/c", "a.Spec.tsx",
    "test.ts", "a/.test.x", "a__tests__", "__tests__x/__tests__/", ""];
  return { api: words.map(word => [word, isAccessorName(word), isPublicApiName(word)]), tests: paths.map(word => [word, isTestFilePath(word)]),
    relative: [["/repo", "/repo/a/b.ts"], ["/repo", "/repo"], ["/repo", "/other/a.ts"], ["/repo", "/repo/..a/b"], ["/repo/a", "/repo/a\\b"]]
      .map(([root, file]) => [root, file, repoRelative(root, file)]),
    planned: [["src/a", "src/a/b"], ["src/a/", "src/ab"], ["src/*.ts", "src/a.ts"], ["src/*.ts", "src/a/b.ts"], ["**/x", "a/b/x"],
      ["**/x", "x"], ["./a", "a"], ["", "a"], ["/", "a"], ["a.b*", "aXbc"]].map(([plan, file]) => [plan, file, matchesPlannedPath(plan, file)]) };
}

function changed(shop) {
  const input = { changed: [...shop.ctx.functions, { ...shop.ctx.functions[0], id: null }] };
  return { anchors: changedAnchors(input), production: productionChanged(input).map(fn => fn.name) };
}

const root = await realpath(await mkdtemp(join(tmpdir(), "anatomia-plan-")));
try {
  const analyzed = {};
  for (const [id, files] of Object.entries(repos)) {
    const repoPath = join(root, id);
    await writeTree(repoPath, files);
    analyzed[id] = { id, repoPath, ctx: await analyze(repoPath, { quiet: true }) };
  }
  const candidates = await collectAllCandidates(Object.values(analyzed));
  const built = await plans(analyzed);
  const layered = built.find(row => row.name === "layered answer").plan;
  assert.ok(layered.layerWarnings.length > 0 && layered.items.some(entry => entry.exemplar));
  assert.ok(built.some(row => row.plan.items.some(entry => entry.duplicates.length)));
  const data = {
    repos, answers, candidates, prompt: buildDecomposePrompt("注文 \"表\"", candidates), hits: hintHits,
    hints: Object.entries(hintHits).map(([name, hits]) => { const { hits: _, ...rest } = fromHits("注文", hits, ["n"]); return { name, ...rest }; }),
    cases: built, parses: parses(candidates), conformance: conformance(built), store: await stored(root, layered),
    warnings: warnings(layered), critical: await critical(root, analyzed.shop), names: names(), changed: changed(analyzed.shop),
  };
  const text = JSON.stringify(data, null, 1).replaceAll(root, "<root>") + "\n";
  if (check) assert.equal(await readFile(target, "utf8"), text, "Golden differs: 09/plan.json");
  else {
    await mkdir(dirname(target), { recursive: true });
    await writeFile(target, text);
  }
  console.log("plan: %d plans, %d answers, %d stored edits", built.length, data.parses.length, edits.length);
} finally {
  await rm(root, { recursive: true, force: true });
}
