// @spec verify — 5 ゲート検証パイプライン
// @spec feature: context 供給（ContextBundle / landing / impact）
// Run after npm run build. Every expected value comes from src/core.ts and src/supply/.
import assert from "node:assert/strict";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { buildContextBundle, buildVerdict } from "../../../dist/core.js";
import { InMemoryCodeGraph } from "../../../dist/graph/in-memory.js";
import { createHashEmbedder } from "../../../dist/providers/hash-embedder.js";
import { assembleBundle, orderBundleSegments } from "../../../dist/supply/bundle.js";
import { _internal } from "../../../dist/supply/gates/convention_drift.js";
import { isTestFilePath } from "../../../dist/supply/gates/index.js";
import { buildDefaultGates, verify } from "../../../dist/supply/verify.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
const root = resolve(import.meta.dirname, "../../../native/tests/golden");
const output = resolve(root, "09/verify.json");

// The recorded contexts carry paths of this checkout. No file exists below "/market", so the
// result depends on the context alone.
const recorded = name => JSON.parse(readFileSync(resolve(root, "context", name + ".json"), "utf8")
  .replaceAll("native/tests/fixtures/" + name, "/" + name));
const live = raw => ({ ...raw, graph: new InMemoryCodeGraph({
  nodes: new Map(raw.graph.nodes), edges: raw.graph.edges,
  adjacency: new Map(raw.graph.adjacency), reverseAdjacency: new Map(raw.graph.reverseAdjacency),
  ...(raw.graph.types ? { types: raw.graph.types } : {}),
}) });
const market = recorded("market");
const anchor = name => market.functions.find(f => f.name === name).id;
const node = (id, name, filePath) => ({ id, name, signature: `${name}(int value)`,
  sourceRange: { start: { line: 1, column: 0 }, end: { line: 3, column: 1 }, filePath } });

const forbidden = (id, from, to, severity) => ({ id, scope: "domain", description: `${from} は ${to} を呼ばない`,
  predicate: { type: "EdgeForbidden", from: { namePattern: from }, to: { namePattern: to }, kind: "calls" }, severity });
const rules = [
  ...market.rules,
  forbidden("market/no-round#0", "^(sum|checkout|newTotal)$", "^(round|discount)$", "block"),
  { id: "layers/cap#0", scope: "global", description: "呼び出しは 1 つまで",
    predicate: { type: "And", children: [
      { type: "FanOutCap", target: { pathPattern: "checkout" }, max: 0.5, kind: "calls" },
      { type: "Or", children: [{ type: "FanInCap", target: { namePattern: "^discount$" }, max: 0 },
        { type: "NoCycle", scope: {}, kind: "calls" }] },
    ] }, severity: "warn" },
  { id: "idle/none#0", scope: "global", description: "使わない規則", predicate: { type: "NoCycle", scope: {} }, severity: "block" },
  { id: "bare", scope: "global", description: "名前だけ",
    predicate: { type: "Not", child: { type: "FanInCap", target: { kind: "class", tags: ["hot"] }, max: 3 } }, severity: "warn" },
];
const result = (domain, implementors, violations = []) => ({ domain, role: "policy", implementors, violations, conforms: !violations.length });
const patches = {
  plain: {},
  busy: {
    rules,
    policyResults: [result("layers", [anchor("checkout")]), result("idle", []),
      result("bare", [], [{ ruleId: "bare", anchors: [], evidence: "e", severity: "info" }])],
    domains: [market.domains[0], { domain: "receipt", role: "semantic", description: "領収書", implementors: [anchor("checkout"), anchor("discount")], violations: [], conforms: true },
      { domain: "empty", role: "semantic", description: "まだ無い", implementors: [], violations: [], conforms: true }],
    links: [
      { from: "/elsewhere/market/src/order.cpp", to: "spec:a", confidence: 0.3, evidence: "semantic" },
      { from: ".\\src\\order.cpp", to: "spec:b", confidence: 0.45, evidence: "semantic" },
      { from: anchor("discount"), to: "spec:c", confidence: 0.2, evidence: "structural" },
      ...market.links,
    ],
  },
  unlinked: { links: [], specClauses: [], rules: [] },
};
const contextOf = (name, patch) => live({ ...recorded(name), ...patches[patch] });

// ── Context bundles ───────────────────────────────────────────────────────
const spy = store => ({ get: async key => store.get(key), set: async (key, value) => { store.set(key, JSON.parse(JSON.stringify(value))); } });
const requests = [
  { task: "会計に割引を足す" }, { task: "analyze" }, { task: "", domainHints: [] },
  { task: "checkout", domainHints: ["receipt", "market", "receipt"] },
  { task: "checkout total", domainHints: ["", "", "unknown"], topClauses: 1, topExemplars: 2 },
  { task: "領収書", maxBundleBytes: 6000 }, { task: "領収書", maxBundleBytes: 1 },
  { task: "領収書", maxBundleBytes: 0, topExemplars: 0.5 }, { task: "会計", maxBundleBytes: -5, topClauses: 0 },
];
const bundles = [];
for (const [name, patch] of [["market", "plain"], ["market", "busy"], ["recovery", "plain"]]) {
  for (const request of requests) {
    const stored = new Map();
    const bundle = await buildContextBundle(contextOf(name, patch), request, spy(stored));
    assert.equal(stored.size, 1);
    bundles.push({ name, patch, request, key: [...stored.keys()][0], text: JSON.stringify(bundle), segments: orderBundleSegments(bundle) });
  }
}
const clause = (id, heading) => ({ id, sourceFile: "s.md", heading, text: "本文", embedding: null });
const pieces = [
  { landingAnchors: [], rules: [], specClauses: [], exemplars: [], impactRadius: [], existingDomains: [] },
  {
    landingAnchors: ["b", "a", "b"], rules: [rules[4], rules[1], { ...rules[1], description: "二つ目" }, rules[2]],
    specClauses: [clause("\ue000", "後"), clause("\ud83d\ude00", "先"), clause("a", "A"), clause("a", "B")],
    exemplars: [node("b", "two", "a.ts"), node(null, "none", "a.ts"), node("a", "one", "a.ts"), node("b", "three", "a.ts")],
    impactRadius: ["z", "c", "z"], existingDomains: ["切り絵", "b", "a", "b"],
    nearestEntries: [{ entryId: "e2", classes: ["cli-command", "process-main"], name: "main", path: "src/main.ts", distance: 2 },
      { entryId: "e1", classes: [], name: "job", path: "src/job.ts", distance: 0 }],
  },
].map(inputs => {
  const { bundle, contentKey } = assembleBundle(inputs);
  return { inputs, contentKey, text: JSON.stringify(bundle), segments: orderBundleSegments(bundle) };
});

// ── Gates ─────────────────────────────────────────────────────────────────
const edge = (from, to, kind = "calls") => ({ from, to, kind });
function graphOf(functions, edges) {
  const index = key => {
    const map = new Map();
    for (const item of edges) map.set(item[key], [...(map.get(item[key]) ?? []), item]);
    return [...map];
  };
  return { nodes: functions.filter(f => f.id !== null).map(f => [f.id, { id: f.id, name: f.name, kind: "function", sourceRange: f.sourceRange }]),
    edges, adjacency: index("from"), reverseAdjacency: index("to") };
}
const zero = { median: 0, upper: 0, n: 1 };
const cutoffs = (coupling, shared) => ({ domainOverlap: zero, sharedStateFanIn: { ...zero, upper: shared }, crossDomainDepth: zero,
  cyclomatic: zero, fanIn: zero, fanOut: zero, coupling: { ...zero, upper: coupling } });
const work = [
  node("c1", "loadOrder", "src/order/load.ts"), node("c2", "SaveOrder", "src/order/save.ts"),
  node("c3", "order_total", "src\\order\\total.ts"), node("c4", "OrderView", "src/order/view.tsx"),
  node("c5", "checksOrder", "src/order/__tests__/order.ts"), node("c6", "lone", "./src/order/lone.ts"),
  node(null, "nameless", "src/order/load.ts"), node("c7", "loadOrder", "src/order/again.spec.ts"),
];
const typed = (id, name, enclosingType) => ({ ...node(id, name, "src/shop.cpp"), enclosingType });
const siblings = (...names) => names.map((name, i) => node("s" + i, name, name.endsWith("View") ? "src/a.jsx" : "src/a.ts"));
const base = [edge("c1", "c2"), edge("c2", "c3", "writes")];
const dense = [...base, edge("c1", "c3"), edge("c3", "c1"), edge("c6", "c3", "reads"), edge("c1", "c3", "writes"), edge("c5", "c1"), edge("c4", "c1")];
const linked = [
  { from: "c2", to: "spec:x", confidence: 0.2, evidence: "semantic" }, { from: "c2", to: "spec:y", confidence: 0.4, evidence: "semantic" },
  { from: "/abs/src/order/save.ts", to: "spec:x", confidence: 0.35, evidence: "semantic" },
  { from: "order/total.ts", to: "spec:x", confidence: 1, evidence: "explicit" },
  { from: ".\\src\\order\\lone.ts", to: "spec:z", confidence: 0.005, evidence: "semantic" },
  { from: "rc/order/load.ts", to: "spec:z", confidence: 1, evidence: "explicit" },
];
const cards = [{ domain: "z-order", text: "loadOrder loadOrder(int value)\nSaveOrder SaveOrder(int value)" }, { domain: "a-cash", text: "全く別の話" }];
const gateCases = [
  { name: "empty", changed: [], edges: [] },
  { name: "bare", changed: work, edges: base },
  { name: "full", changed: work, edges: dense, baseEdges: base, rules, links: linked, thresholds: cutoffs(2.5, 0), siblings: siblings("readItem", "writeItem", "ItemView"), domainCards: cards },
  { name: "strict", changed: work, edges: dense, rules: [forbidden("w/a#0", "^load", "^order_", "warn"), forbidden("b/a#0", "^load", "^Save", "block"), forbidden("b/b#0", "^order_", "^load", "block")],
    links: linked, thresholds: cutoffs(1, 1), siblings: siblings("read_total", "write_total"), domainCards: cards, strict: true },
  { name: "cutoff", changed: work, edges: dense, links: linked, siblings: siblings("ItemView", "OtherView"), strict: true, minConfidence: 0 },
  { name: "high", changed: work.slice(0, 3), edges: dense, baseEdges: dense, links: linked, thresholds: cutoffs(0, 0), siblings: siblings("a-b", "c-d"), minConfidence: 0.9, similarity: 0.01, domainCards: cards },
  { name: "worse", changed: work.slice(0, 3), edges: dense, baseEdges: [], thresholds: cutoffs(1 / 3, 1e21), siblings: [node(null, "x", "a.ts")], similarity: 1.5, domainCards: cards },
  { name: "words", changed: work, edges: base, siblings: siblings("size", "clear", "loadItem") },
  { name: "only words", changed: work, edges: base, siblings: siblings("size", "clear") },
  { name: "constructors", changed: [...work, typed("c8", "Order", "shop::Order"), typed("c9", "Order", "Cart"), typed("c10", "size", "shop::Order")], edges: base,
    siblings: [typed("s8", "Cart", "Cart"), typed("s9", "Till", "shop::Till"), ...siblings("read_item")] },
  { name: "only constructors", changed: work, edges: base, siblings: [typed("s8", "Cart", "Cart"), typed("s9", "Till", "shop::Till")] },
  { name: "ties", changed: work, edges: base, siblings: siblings("loadItem", "SaveItem") },
];
const gates = [];
for (const item of gateCases) {
  const everyone = [...work, ...(item.siblings ?? [])];
  const graph = graphOf(everyone, item.edges);
  const baseGraph = item.baseEdges ? graphOf(everyone, item.baseEdges) : undefined;
  const input = { changed: item.changed, graph: live({ graph }).graph };
  if (baseGraph) input.baseGraph = live({ graph: baseGraph }).graph;
  for (const key of ["rules", "links", "thresholds", "siblings", "domainCards"]) if (item[key]) input[key] = item[key];
  const verdict = await verify(input, buildDefaultGates(
    { embed: createHashEmbedder(), ...(item.similarity === undefined ? {} : { similarityThreshold: item.similarity }) },
    { ...(item.strict ? { strictSpecLinkage: true } : {}), ...(item.minConfidence === undefined ? {} : { specLinkageMinConfidence: item.minConfidence }) }));
  const { edges, baseEdges, ...rest } = item;
  gates.push({ ...rest, graph, ...(baseGraph ? { baseGraph } : {}), expected: verdict });
}
// The embedder may return fewer vectors than texts, or vectors of any length.
const vectors = [];
for (const rows of [[], [[1, 0]], [[1, 0], [1]], [[1, 0], [0, 1], [3, 4, 5]], [[0, 0], [1, 1], [1, 1]], [[1, 2], [2, 4], [2, 4]], [[0.1, 0.2], [0.3, 0.1], [0.2, 0.41]]]) {
  const gate = buildDefaultGates({ embed: async () => rows })[1];
  vectors.push({ rows, expected: await gate.run({ changed: work.slice(0, 2), graph: live({ graph: graphOf(work, []) }).graph, domainCards: cards }) });
}
const names = ["loadOrder", "load", "Load", "LoadOrder", "load_order", "load_Order", "_load", "load__x", "1abc", "1_2", "x9", "", "a-b", "読む", "A", "loadURL", "loadX9", "a_b9", "a_"];
const texts = {
  styles: names.map(name => ({ name, style: _internal.caseStyle(name), component: _internal.isJsxComponent(name, "a/b.tsx") })),
  dominant: [[], ["snake", "camel"], ["b", "a", "b", "a"], ["x", "y", "y"], ["\ue000", "\ud83d\ude00"]].map(values => ({ values, expected: _internal.dominant(values) })),
  suffix: [[], ["loadOrder"], ["loadOrder", "saveOrder"], ["loadOrder", "save"], ["a_b", "c_b"], ["a_", "b_"], ["aB1c", "xB1c"], ["a_b", "aB"], ["load", "load"]].map(values => ({ values, expected: _internal.commonSuffix(values) })),
  components: [undefined, "", "a.ts", "a.jsx", "a.TSX", "a.tsx.ts"].map(path => ({ ...(path === undefined ? {} : { path }), expected: _internal.isJsxComponent("Button", path) })),
  tests: ["src/__tests__/a.ts", "src\\__TESTS__", "__tests__x/a.ts", "a.test.ts", "a.Spec.js", "a.test.", "a.test.ts/b.ts", "a.tests.ts", "x/a.spec.d.ts", "", "test.ts", ".test.x"].map(path => ({ path, expected: isTestFilePath(path) })),
};

// ── Verdicts ──────────────────────────────────────────────────────────────
const tsFile = (path, body) => `diff --git a/${path} b/${path}\nindex 1..2 100644\n--- a/${path}\n+++ b/${path}\n@@ -1,2 +1,9 @@ context\n${body}`;
const added = lines => lines.split("\n").map(line => "+" + line).join("\n") + "\n";
const newTotal = added("export function newTotal(price: number): number {\n  return discount(round(price));\n}\nexport function Checkout_all(): void { newTotal(1); }");
const cpp = "int order_total(int value) { return fee(value); }\nstruct Till { void Open() { order_total(1); } };";
const deep = "(".repeat(520) + "1" + ")".repeat(520) + ";";
const diffs = {
  empty: "",
  words: "ただの文章です",
  tsChange: tsFile("src/checkout.ts", newTotal + " // same\n-old line\n\\ No newline at end of file\n"),
  many: tsFile("src/checkout.ts", newTotal) + tsFile("src/order.cpp", added(cpp)) + tsFile("src/order.test.ts", added("function checksOrder() { return 1; }"))
    + "diff --git a/src/old.ts b/src/old.ts\ndeleted file mode 100644\n--- a/src/old.ts\n+++ /dev/null\n@@ -1 +0,0 @@\n-function old() {}\n"
    + "diff --git a/logo.png b/logo.png\nBinary files differ\n",
  windows: tsFile("src/checkout.ts", newTotal).replaceAll("\n", "\r\n"),
  noGitLines: `--- a/src/checkout.ts\t2026-01-01\n+++ b/src/checkout.ts\t2026-01-02\n@@ -1 +1 @@\n${newTotal}--- a/src/order.cpp\n+++ b/src/order.cpp\n@@ -1 +1 @@\n${added(cpp)}`,
  sharp: tsFile("src/Cashier.cs", added("class Till { int Total(int value) { return Round(value); } int Round(int v) { return v; } }")),
  component: tsFile("src/Receipt.tsx", added("export function Receipt() { return <b>{checkout(1)}</b>; }\nconst Row = () => <i/>;")),
  deletedOnly: "--- a/src/checkout.ts\n+++ /dev/null\n@@ -1 +0,0 @@\n-function gone() {}\n",
  rawCpp: cpp,
  hunkOnly: "@@ -1 +1 @@\n+int order_total(int value) { return fee(value); }\n",
  hunkLater: "int before();\r@@ -1 +1 @@\n+int order_total(int value) { return 1; }\n",
  oddHeader: "--- \n+++ b/\n@@ -1 +1 @@\n+int zero() { return 0; }\n",
  timestamps: "--- a/x.ts\tone\rtwo\n+++ b/src/x.ts\tone\rtwo\tthree\n@@ -1 +1 @@\n+function x() { return 1; }\n",
  deep: tsFile("src/checkout.ts", added(deep)),
  deepRaw: "int x = " + deep,
  deepData: tsFile("config/table.json", added(deep)) + tsFile("src/order.cpp", added(cpp)),
  deepMany: tsFile("src/checkout.ts", newTotal) + tsFile("src/deep.cpp", added("int x = " + deep)),
  broken: tsFile("src/checkout.ts", added("export function half(price: number {\n  return discount(price;\n}\nfunction whole() { return checkout(2); }")),
};
const reply = { summary: "newTotal newTotal(price: number): number", rules: ["Checkout_all Checkout_all(): void"], specRefs: ["会計"], complexity: "low" };
const verdicts = [];
async function verdictCase(patch, diff, target, provided) {
  const opts = provided ? { providers: {
    llm: async () => { if (provided === "llm-error") throw new Error("model が答えない"); return JSON.stringify(reply); },
    embed: provided === "embed-error" ? async () => { throw new Error("embed が答えない"); } : createHashEmbedder(),
    llmModelId: "fixture", embedModelId: "hash", describe: () => "" }, embeddingCache: spy(new Map()) } : undefined;
  const row = { patch, diff, ...(target === undefined ? {} : { target }), ...(provided ? { provided } : {}) };
  try {
    const verdict = await buildVerdict(contextOf("market", patch), diffs[diff], target, opts);
    verdicts.push({ ...row, text: JSON.stringify(verdict) });
  } catch (error) {
    verdicts.push({ ...row, error: error.message });
  }
}
for (const patch of Object.keys(patches)) for (const diff of Object.keys(diffs)) await verdictCase(patch, diff);
for (const target of ["", "src/checkout.ts", "src/order.cpp", "src/new.test.ts"]) {
  for (const diff of ["tsChange", "many", "rawCpp", "hunkOnly"]) await verdictCase("busy", diff, target);
}
for (const target of ["", "notes.TXT", "src/checkout.TS"]) await verdictCase("plain", "deepRaw", target);
for (const provided of ["hash", "llm-error", "embed-error"]) for (const diff of ["tsChange", "many", "words"]) await verdictCase("busy", diff, undefined, provided);

const bytes = JSON.stringify({ patches, bundles, pieces, gates, vectors, cards, changed: work.slice(0, 2), texts, diffs, reply, verdicts }) + "\n";
if (args.length) {
  assert.equal(readFileSync(output, "utf8"), bytes);
} else {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, bytes);
}
console.log("verify", bundles.length, "bundles", gates.length, "gate sets", verdicts.length, "verdicts", bytes.length, "bytes");
