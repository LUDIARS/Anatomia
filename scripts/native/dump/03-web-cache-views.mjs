// Node 22 is the oracle for the views that a prepare run derives from one analyzed context.
import { mkdir, mkdtemp, readFile, realpath, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { buildVisData } from "../../../dist/adapters/web/vis-data.js";
import { analyze } from "../../../dist/core.js";
import { buildDomainViewPayload } from "../../../dist/domains/domain-view-payload.js";
import { loadTaxonomyResolver } from "../../../dist/domains/retune/load-taxonomy.js";
import { aggregateDomainUnits } from "../../../dist/domains/view-graph.js";
import { createSceneModel } from "../../../dist/integral/scene.js";
import { describeCodeSymbol } from "../../../dist/knowledge/code-symbol.js";
import { evaluateModulesFromGraph } from "../../../dist/modules/evaluate.js";
import { buildReview } from "../../../dist/review/build.js";
import { buildBusinessDomainViewPayload } from "../../../dist/web-cache/business-domain-view.js";
import { prepareDomainCorrespondenceWebCache } from "../../../dist/web-cache/domain-correspondence.js";
import { buildEntryPointViewPayload } from "../../../dist/web-cache/entrypoint-view.js";
import { buildProgramDomainViewPayload } from "../../../dist/web-cache/program-domain-view.js";
import { buildSceneModules } from "../../../dist/web-cache/scene-modules.js";
import { buildSceneViewPayload } from "../../../dist/web-cache/scene-view.js";
import { buildSearchCorpus } from "../../../dist/web-cache/search-corpus.js";
import { prefilter, searchCorpus } from "../../../dist/web-cache/search.js";

const out = fileURLToPath(new URL("../../../native/tests/golden/03/web-cache/views.json", import.meta.url));
const check = process.argv.includes("--check");
// An operator plugin directory would replace the ontology of the samples.
delete process.env.ANATOMIA_PLUGIN_DIR;
const json = value => JSON.stringify(value, null, 2) + "\n";

const domain = (name, pathPattern, extra = {}) => ({ name, description: name, presetRules: [], templateRules: [], membership: [{ pathPattern }], ...extra });
const forbidden = (callerPattern, calleePattern) => ({ preset: "forbiddenCall", params: { callerPattern, calleePattern, by: "path", kind: "calls" } });

// A domain layer that calls the screen, a function that belongs to another folder by its calls,
// a cycle, a copied function, classes, and domain names that are array indices.
const shop = {
  "src/ui/panel.ts": `import { total, tax } from "../core/model.js";
import { clamp } from "../shared/util.js";
export class PanelView { draw(n: number): number { return clamp(total(n)) + tax(n); } layout(n: number): number { return this.draw(n); } }
export function layout(n: number): number { return new PanelView().draw(n) + total(n + 1); }
export function stray(n: number): number { return total(n) + tax(n) + clamp(n); }
export function main(): number { return layout(1); }
`,
  "src/core/model.ts": `import { layout } from "../ui/panel.js";
import { clamp } from "../shared/util.js";
export function total(n: number): number { return tax(n) + clamp(n); }
export function tax(n: number): number { return n > 10 ? total(n - 10) : n; }
export function report(n: number): number { return layout(n) + layout(n + 1); }
export class Ledger { post(n: number): number { return total(n); } 合計(n: number): number { return this.post(n); } }
`,
  "src/shared/util.ts": "export function clamp(n: number): number { return n < 0 ? 0 : n; }\nexport function unused(n: number): number { return n * 2; }\n",
  "src/copy/util.ts": "export function clamp(n: number): number { return n < 0 ? 0 : n; }\nexport function twice(n: number): number { return n * 2; }\n",
  // The same layer: one folder joins the core by its calls and one stays alone.
  "src/ledger/book.ts": "import { total } from \"../core/model.js\";\nexport function book(n: number): number { return total(n) + total(1); }\nexport function page(n: number): number { return book(n); }\n",
  "src/idle/idle.ts": "export function idle(): number { return 0; }\n",
  "tools/scratch.ts": "import { report } from \"../src/core/model.js\";\nexport function scratch(): number { return report(3); }\nexport const start = scratch;\n",
  "spec/domains/shop.json": json([
    domain("ui", "/ui/", { specRefs: ["画面"] }),
    domain("core", "/core/", { specRefs: ["Model"], presetRules: [forbidden("/core/", "/ui/")] }),
    domain("10", "/(shared|copy)/"), domain("9", "/shared/"),
    { name: "no-core-to-ui", role: "policy", description: "core/ must not call ui/", templateRules: [], presetRules: [forbidden("/core/", "/ui/")] },
  ]),
  "spec/feature/model.md": "---\ntype: feature\ntitle: Model\nx-anatomia:\n  kind: specification\n  id: spec:shop/model\n---\n# Model\n\nThe total is taxed in `src/core/model.ts`.\n\n## 画面\n\nThe panel in `src/ui/panel.ts` draws it.\n",
  ".anatomia/entrypoints.json": json({ include: [{ namePattern: "^(main|report)$" }, { pathGlob: "tools/**" }] }),
  ".anatomia/layers.json": json({ mergeCouplingThreshold: 1, order: ["domain", "presentation"], layers: [
    { glob: "src/core/**", layer: "domain" }, { glob: "src/ledger/**", layer: "domain" }, { glob: "src/idle/**", layer: "domain" }, { glob: "src/ui/**", layer: "presentation" }, { glob: "src/shared/**", layer: "kernel" },
  ] }),
};
// Without a declaration of layers, domains or entries.
const plain = {
  "app/a.cpp": "struct Base { virtual void run(); };\nstruct Left : Base { void run() override { step(); } void step() { run(); } };\nint main() { Left left; left.run(); missing(); return 0; }\n",
  "infrastructure/db.cpp": "int fetch() { return 42; }\nint store() { return fetch(); }\n",
};
const empty = { "README.md": "# Nothing\n" };

const revision = (path, line) => ({ sourceRevision: "r1", contentFingerprint: "f", ...(path ? { sourcePath: path } : {}), ...(line ? { sourceRange: { startLine: line, endLine: line + 1 } } : {}) });
const node = (id, kind, data, path, line) => ({ id, kind, revision: revision(path, line), ...(data ? { data } : {}) });
const link = (kind, from, to, evidence) => ({ id: `${kind}:${from}:${to}`, kind, from, to, ...(evidence ? { evidence } : {}) });
const boundary = { inScope: ["買う", 1, "払う"], outOfScope: "none" };
const nodes = [
  node("domain:shop/checkout", "domain", { name: "会計", purpose: "払う", boundary }), node("domain:shop/cart", "domain", { name: "", boundary: [] }),
  node("domain:shop/Alpha", "domain"), node("domain:shop/item", "domain", { name: 7, purpose: null, boundary: null }),
  node("spec-clause:shop/b", "spec-clause", { heading: "見出し", excerpt: "抜粋" }, "spec/b.md", 4), node("spec-clause:shop/a", "spec-clause", { heading: "" }),
  node("spec-clause:shop/c", "spec-clause", {}, "spec/c.md"),
  node("code-symbol:shop/pay", "code-symbol", { name: "pay" }, "src/pay.ts", 3), node("code-symbol:shop/pick", "code-symbol", {}, "src/ui/panel.ts", 9),
  node("code-symbol:shop/lost", "code-symbol"),
  node("program-domain:shop/core", "program-domain", { layer: "domain" }), node("program-domain:shop/ui", "program-domain", {}),
];
const edges = [
  link("subdomain-of", "domain:shop/item", "domain:shop/cart"), link("subdomain-of", "domain:shop/Alpha", "domain:shop/cart"),
  link("domain-relates-domain", "domain:shop/checkout", "domain:shop/cart", { relation: "customer-supplier", rationale: "順番" }),
  link("domain-relates-domain", "domain:shop/cart", "domain:shop/checkout", { relation: "無い", rationale: 1 }),
  link("domain-relates-domain", "domain:shop/cart", "domain:shop/Alpha"),
  link("domain-owns-spec", "domain:shop/checkout", "spec-clause:shop/b"), link("domain-owns-spec", "domain:shop/checkout", "spec-clause:shop/a"),
  link("domain-owns-spec", "domain:shop/cart", "spec-clause:shop/c"),
  link("domain-owns-code", "domain:shop/checkout", "code-symbol:shop/pay"), link("domain-owns-code", "domain:shop/item", "code-symbol:shop/pick"),
  link("program-domain-contains-code", "program-domain:shop/core", "code-symbol:shop/pay"),
  link("program-domain-contains-code", "program-domain:shop/ui", "code-symbol:shop/pick"),
  link("program-domain-contains-code", "program-domain:shop/ui", "code-symbol:shop/lost"),
  link("code-relates-spec", "code-symbol:shop/pay", "spec-clause:shop/b"),
];
const clauses = [
  { id: "spec-clause:shop/a", sourceFile: "spec/a.md", heading: "A の節", text: "本文", level: 1, sourceLines: { start: 2, end: 3 } },
  { id: "spec-clause:shop/c", sourceFile: "spec/other.md", heading: "C", text: "c の本文", level: 1 },
];
const graphOf = extra => ({ head: null, transactions: [], nodes: new Map([...nodes, ...extra].map(item => [item.id, item])), edges: new Map(edges.map(item => [item.id, item])) });

const anchor = path => ({ path, startLine: 1, endLine: 2, detector: "d", reason: "r" });
const scene = (id, extra = {}) => ({ id, nativeIdentity: id, referenceKeys: [], label: id + " label", kind: "screen", origin: "static-code", sourceRevision: "r1",
  identityBasis: "native-id", sourceAnchor: anchor("src/x.ts"), aliases: [], tombstone: false, entryCodeSymbolIds: [], reachedCodeSymbolIds: [], activeDomainIds: [],
  relatedSpecClauseIds: [], containedSceneIds: [], transitionSceneIds: [], elements: [], annotation: null, ...extra });
const element = (id, path) => ({ id, label: id + "!", sourceAnchor: anchor(path), realizedByCodeSymbolIds: [] });
const inspectionOf = reached => {
  const scenes = [
    scene("pay", { activeDomainIds: ["domain:shop/checkout", "domain:shop/cart"], entryCodeSymbolIds: ["code-symbol:shop/pay"], reachedCodeSymbolIds: reached, transitionSceneIds: ["cart"],
      elements: [element("remote", "https://example.invalid/a.png"), element("drive", "C:\\shots\\a.png"), element("root", "/a.png"), element("up", "shots/../a.png"),
        element("text", "a.png.txt"), element("ok", "shots\\会計.WebP"), element("later", "b.jpg")] }),
    scene("cart", { referenceKeys: ["CartView", "OtherView"], activeDomainIds: ["domain:shop/cart"], reachedCodeSymbolIds: reached.slice(0, 1), annotation: { sceneId: "cart", label: "かご" } }),
    scene("PayPanel", { activeDomainIds: ["domain:shop/checkout"], annotation: { sceneId: "PayPanel", description: "説明" } }),
    scene("bare", { elements: [element("tiff", "a.tiff")] }),
    scene("gone", { tombstone: true, activeDomainIds: ["domain:shop/item"], entryCodeSymbolIds: ["code-symbol:shop/pick"], reachedCodeSymbolIds: reached }),
  ];
  return { manifest: { schemaVersion: 1, projectionSchema: 1, projectId: "shop", knowledgeHead: "h", sourceRevision: "r1", definitionFingerprint: "f", scenes: [] },
    scenes, observations: [], stale: false, staleReasons: [] };
};
const screens = { screens: [
  { name: "OtherView", file: "src/other.tsx", line: 1, kind: "view", stack: "web", contains: ["Row", "Row2"], navigatesTo: ["PayPanel"], reason: "r", domains: [] },
  { name: "CartView", file: "src/ui/panel.ts", line: 1, kind: "page", stack: "native", contains: [], navigatesTo: [], reason: "r", domains: [] },
  { name: "PayPanel", file: "src/pay.ts", line: 1, kind: "hud", stack: "unity", contains: [], navigatesTo: ["/x"], reason: "r", domains: [] },
], summary: { total: 3, byStack: {}, byKind: {}, edges: 0 } };
const sceneList = [{ id: "s2", label: "場面", domains: ["core", "missing", "ui"] }, { id: "s1", domains: ["9", "10"] }];

const visUnits = Array.from({ length: 75 }, (_, i) => String((i * 37) % 75));
const units = {
  implementors: Array.from({ length: 400 }, (_, i) => "n" + i),
  nodes: [...Array.from({ length: 390 }, (_, i) => ({ id: "n" + i, group: i % 7 ? visUnits[(i * i) % 75] : "g" + (i % 4), color: i % 5 ? "#" + i : null, name: "f" + i })),
    { id: "n390", group: "", color: "#0", name: "" }, { id: "alien", group: "x", color: "#1", name: "x" }, { id: "n0", group: "again", color: "#2", name: "twice" }],
  edges: Array.from({ length: 1500 }, (_, i) => ({ from: "n" + ((i * 7) % 400), to: "n" + ((i * 13 + 5) % 395) })),
};

const corpus = { entries: [
  { kind: "function", ref: "a1", title: "payTotal", file: "src/pay.ts", line: 3, domains: ["会計", "core"], module: "src", text: "pay(n): " + "x".repeat(130) + "😀" },
  { kind: "function", ref: "a2", title: "PAY", file: "src/pay.ts", line: 0 }, { kind: "domain", ref: "core", title: "core", domains: ["core"], text: "3 functions; conforms" },
  { kind: "module", ref: "src/pay", title: "src/pay", file: "src/pay", text: "" }, { kind: "spec", ref: "clause", title: "支払い", file: "spec/pay.md", text: "PAY の節" },
  { kind: "function", ref: "a1", title: "payTotal", file: "src/copy.ts" }, { kind: "spec", ref: "none", title: "関係なし" },
  ...Array.from({ length: 70 }, (_, i) => ({ kind: "function", ref: "m" + i, title: "many" + ((i * 29) % 70), text: i % 3 ? "bulk" : "" })),
] };
const queries = [
  ["  支払い pay ", ['```json\n{"keywords":["Pay","支払い","p",3],"kinds":["function","spec","class"],"intent":"払う"}\n```', '[{"ref":"clause","reason":"節"},{"ref":"a1"},{"ref":"nope","reason":"x"},{"reason":"y"},null,{"ref":"a1","reason":2}]']],
  ["PAY total", ["not json", "neither"]], ["many bulk", ['{"keywords":"bulk","kinds":"module"}', '{"ref":"m5","reason":"one"}']],
  ["many", ["null", "[]"]], ["a", ["{}"]], ["zz", ['{"keywords":["src"],"kinds":[]}', null]], ["core", [null, "null"]], ["  ", []],
  ["かな", ['{"keywords":["関係"],"kinds":["domain"],"intent":5}', '[{"ref":"none","reason":""}]']],
];

async function save(root, tree) {
  for (const [path, bytes] of Object.entries(tree)) {
    await mkdir(dirname(join(root, path)), { recursive: true });
    await writeFile(join(root, path), bytes);
  }
}

// The identity of a derived domain holds the path of its modules, so the repository is analyzed by
// the current directory and every byte is the same on every machine.
async function views(name, tree, state, correspondence) {
  const repo = ".";
  await save(repo, tree);
  const ctx = await analyze(repo, { quiet: true });
  const { evaluation, index } = await evaluateModulesFromGraph(ctx.graph, ctx.functions);
  const graph = await buildVisData(ctx, undefined, { moduleResolver: await loadTaxonomyResolver(repo) });
  const review = await buildReview(ctx);
  const program = (query, report, knowledge) => buildProgramDomainViewPayload(ctx, evaluation, graph, query, report, knowledge);
  const none = { programDomains: [], businessDomains: [], specClauses: [] };
  const bare = await program(none);
  const proposals = (await program(none, review)).proposals.map(item => item.proposalId);
  // The proposal ids and the program domains only exist after the first derivation.
  const tasks = [{ id: "t1", status: "open" }, { id: "t2", status: "done" }, { id: "t3", status: "closed" }, { id: 4, status: "open" }]
    .map((task, i) => node(proposals[i] ?? "refactoring-proposal:none/" + i, "refactoring-proposal", { task }));
  const ids = bare.layers.flatMap(layer => layer.domains.map(item => item.id));
  const linked = { ...correspondence, programDomains: correspondence.programDomains.map((row, i) => ({ ...row, programDomainId: ids[i] ?? row.programDomainId })) };
  const reached = ctx.functions.filter(fn => fn.name === "main" || fn.name === "total")
    .map(fn => describeCodeSymbol("shop", repo, fn, "r1").symbolId);
  const inspection = inspectionOf(reached);
  return { name, tree, tasks, linked, reached,
    domainView: await buildDomainViewPayload(ctx, undefined, graph.nodes, graph.edges),
    sceneModules: await buildSceneModules(ctx, evaluation, index, createSceneModel(sceneList)),
    corpus: await buildSearchCorpus(ctx, evaluation, index),
    program: { bare, full: await program(linked, review, graphOf(tasks)) },
    entrypoints: [await buildEntryPointViewPayload(ctx), await buildEntryPointViewPayload(ctx, { projectId: "shop", screens, knowledgeState: state, sceneInspection: inspection })],
  };
}

async function dump(root) {
  const state = graphOf([]);
  const cache = join(root, "cache"), home = process.cwd();
  const correspondence = await prepareDomainCorrespondenceWebCache(cache, state);
  const inspection = inspectionOf(["code-symbol:shop/pay"]);
  const samples = [];
  try {
    for (const [name, tree] of [["shop", shop], ["plain", plain], ["empty", empty]]) {
      await mkdir(join(root, name));
      process.chdir(join(root, name));
      samples.push(await views(name, tree, state, correspondence));
    }
  } finally {
    process.chdir(home);
  }
  const searches = [];
  for (const [query, replies] of queries) {
    const prompts = [];
    const result = await searchCorpus(corpus, query, async prompt => {
      const reply = replies[prompts.push(prompt) - 1];
      if (reply === null) throw new Error("offline");
      return reply;
    });
    searches.push({ query, replies, prompts, result });
  }
  const filters = [[["PAY", "x"], [], 60], [["pay", "many1"], ["function"], 3], [["p"], [], 60], [["bulk"], [], undefined]]
    .map(([keywords, kinds, limit]) => ({ keywords, kinds, limit: limit ?? null, refs: prefilter(corpus.entries, keywords, kinds, limit).map(entry => entry.ref) }));
  return { nodes, edges, clauses, screens, scenes: inspection.scenes, sceneList, samples,
    correspondence: { value: correspondence, file: await readFile(join(cache, "web/domain-correspondence.json"), "utf8") },
    scene: buildSceneViewPayload(inspection, screens, correspondence),
    business: [buildBusinessDomainViewPayload(state, correspondence, inspection, clauses, screens.screens.map(item => item.file)), buildBusinessDomainViewPayload(state, correspondence, inspection)],
    units: { ...units, limits: [60, 5].map(maxUnits => ({ maxUnits,
      result: aggregateDomainUnits(units.implementors, units.nodes.map(item => ({ id: item.id, group: item.group, color: { background: item.color }, _meta: { name: item.name } })), units.edges, { maxUnits }) })) },
    search: { corpus, searches, filters } };
}

const scratch = await realpath(await mkdtemp(join(tmpdir(), "anatomia-web-views-")));
try {
  const bytes = JSON.stringify(await dump(scratch), null, 1) + "\n";
  if (check) {
    if (await readFile(out, "utf8") !== bytes) throw new Error("Golden differs: " + out);
  } else {
    await mkdir(dirname(out), { recursive: true });
    await writeFile(out, bytes);
  }
} finally {
  await rm(scratch, { recursive: true, force: true });
}
