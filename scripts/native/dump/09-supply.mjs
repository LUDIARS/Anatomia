// @spec feature: context 供給（ContextBundle / landing / impact）
// Run after npm run build. Every expected value comes from the Node modules of src/supply/.
import assert from "node:assert/strict";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { InMemoryCodeGraph } from "../../../dist/graph/in-memory.js";
import { computeMetrics, METRIC_KEYS } from "../../../dist/supply/metrics.js";
import { rankExemplars, rankSpecClauses, tokenizeRelevanceText } from "../../../dist/supply/relevance.js";
import { latinTokensForKatakana } from "../../../dist/supply/katakana-latin.js";
import { pickPrecedent, resolveLanding } from "../../../dist/supply/landing.js";
import { buildHotspots } from "../../../dist/supply/hotspots.js";
import { landingInjections, scoreDomains } from "../../../dist/supply/detectors.js";
import { deriveThresholds, isFlagged, percentile } from "../../../dist/supply/thresholds.js";
import { membershipOf, selectSiblings, verifyThresholds } from "../../../dist/supply/verify-inputs.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
const root = resolve(import.meta.dirname, "../../../native/tests/golden");
const output = resolve(root, "09/supply.json");

const live = raw => ({ ...raw, graph: new InMemoryCodeGraph({
  nodes: new Map(raw.graph.nodes), edges: raw.graph.edges,
  adjacency: new Map(raw.graph.adjacency), reverseAdjacency: new Map(raw.graph.reverseAdjacency),
}) });

// A repository whose layers, references and Japanese descriptions pull in different directions.
function studio() {
  const at = line => ({ line, column: 0 });
  const functions = [], nodes = [];
  const add = (id, name, signature, filePath, line = 1) => {
    const sourceRange = { start: at(line), end: at(line + 2), filePath };
    functions.push({ id, name, signature, sourceRange });
    if (id !== null) nodes.push([id, { id, name, kind: "function", sourceRange }]);
  };
  add("a1", "stbi_load", "stbi_load(char*)", "/studio/third_party/stb_image.h", 10);
  add("b2", "loadTexture", "loadTexture(string path)", "/studio/src/render/texture.cpp", 5);
  add("c3", "drawTexture", "drawTexture(Texture t)", "/studio/src/render/texture.cpp", 40);
  add("d4", "KirieDemo", "KirieDemo()", "/studio/samples/kirie/demo.cpp", 3);
  add("e5", "main", "main(int, char**)", "/studio/main.cpp", 1);
  add("f6", "saveGame", "saveGame(Slot slot)", "/studio/app/save/save_game.ts", 7);
  add("g7", "loadGame", "loadGame(Slot slot)", "/studio/app/save/save_game.ts", 21);
  add("h8", "outside", "outside()", "/elsewhere/lib/outside.ts", 2);
  add("i9", "SaveSlot", "SaveSlot()", "/studio/app\\save\\slot.ts", 4);
  add(null, "loadTexture", "loadTexture()", "/studio/src/render/draft.cpp", 8);
  add("j10", "drawTexture", "drawTexture()", "/studio/src/render/legacy.cpp", 40);
  const edges = [["e5", "b2"], ["e5", "c3"], ["d4", "c3"], ["d4", "b2"], ["c3", "a1"], ["b2", "a1"],
    ["e5", "a1"], ["f6", "g7"], ["g7", "f6"], ["h8", "g7"]].map(([from, to]) => ({ from, to, kind: "calls" }));
  const index = key => {
    const map = new Map();
    for (const edge of edges) map.set(edge[key], [...(map.get(edge[key]) ?? []), edge]);
    return [...map];
  };
  const domain = (name, description, implementors) => ({
    domain: name, ...(description === undefined ? {} : { description }), implementors, violations: [], conforms: true,
  });
  return {
    repoPath: "/studio", files: [], functions,
    graph: { nodes, edges, adjacency: index("from"), reverseAdjacency: index("to") },
    domains: [
      domain("texture-render", "テクスチャの描画と実装", ["c3", "b2", "a1", "j10", "missing"]),
      domain("vendored-third-party", "取り込んだ外部ライブラリの実装", ["a1"]),
      domain("samples-and-tools", "demo アプリ群と補助ツール", ["d4"]),
      domain("save-data", "セーブデータの保存と読み込み", ["f6", "g7", "h8"]),
      domain("Save-Data", "セーブデータの保存と読み込み", ["g7", "f6", "i9"]),
      domain("entry", undefined, ["e5"]),
      domain("切り絵", "切り絵を並べる", []),
      domain("ä-domain", "cache layer", ["missing"]),
    ],
  };
}

const texts = [
  "", "   ", "切り絵のデモを実装する", "切り絵のデモをShaderFix", "HTTPServer2Go parseURLQuery", "a_b-c.d9E",
  "シェーダとテクスチャ、レンダリングパイプライン", "レイヤーのキャッシュ", "ｶﾀｶﾅ カタ 仕様", "İstanbul Kelvin K ÀÉ",
  "\ud83d\ude00絵文字\ud83d\ude00", "漢", "漢字", "漢字仮名", "x1Y2z", "「引用」と（括弧）", "㐀㐁鿿ꀀ",
];
const words = ["デモ", "レンダリングのレンダ", "レイヤーとレイヤ", "テストテスト", "インポートとエクスポート", "カタログ", "", "demo"];
const tasks = [
  "切り絵のデモを実装する", "テクスチャの描画を直す", "セーブデータの読み込み", "save data slot", "商品の代金を計算する",
  "会計に割引を足す", "Receipt の合計を表示", "loadTexture", "実装する", "する", "", "全く関係のない話題 xyzzy", "cache layer 描画 保存",
];
const limits = [undefined, 0, 1, 2.9, 100, -1, -1.5, -100, null];

const contexts = [];
for (const name of ["market", "recovery", "studio"]) {
  const raw = name === "studio" ? studio() : JSON.parse(readFileSync(resolve(root, "context", name + ".json"), "utf8"));
  const ctx = live(raw);
  const { detector, layerRules, siblings } = landingInjections(ctx);
  const byTask = [];
  for (const task of tasks) {
    byTask.push({
      task,
      scores: scoreDomains(ctx, task),
      landings: await resolveLanding({ description: task }, detector, layerRules, siblings),
      clauses: rankSpecClauses(task, ctx.specClauses ?? []).map(c => c.id),
      exemplars: rankExemplars(task, ctx.functions).map(f => ctx.functions.indexOf(f)),
    });
  }
  const domains = [];
  for (const { domain } of [...ctx.domains, { domain: "unknown" }]) {
    domains.push({ domain, layer: layerRules.layerFor(domain), siblings: await siblings(domain, null), given: await siblings(domain, "given") });
  }
  const byLimit = limits.map(limit => {
    const value = limit === null ? NaN : limit;
    return {
      ...(limit === undefined ? {} : { limit }),
      clauses: rankSpecClauses("会計 total", ctx.specClauses ?? [], { topClauses: value }).map(c => c.id),
      exemplars: rankExemplars("load total", ctx.functions, { topExemplars: value }).map(f => ctx.functions.indexOf(f)),
      none: rankExemplars("xyzzy", ctx.functions, { topExemplars: value }).map(f => ctx.functions.indexOf(f)),
    };
  });
  const paths = [...new Set(ctx.functions.map(f => f.sourceRange.filePath))];
  const targets = [undefined, "", ...paths, "./src/render/new.cpp", "src\\render\\texture.cpp", "main.cpp", "none/none.ts"];
  const chosen = targets.map(target => ({
    ...(target === undefined ? {} : { target }),
    all: selectSiblings(ctx, target, []).map(f => ctx.functions.indexOf(f)),
    others: selectSiblings(ctx, target, ctx.functions.slice(0, 2)).map(f => ctx.functions.indexOf(f)),
  }));
  const metrics = await computeMetrics(ctx.graph, membershipOf(ctx));
  contexts.push({
    name, ...(name === "studio" ? { context: raw } : {}), byTask, domains, byLimit, siblings: chosen,
    hotspots: await buildHotspots(ctx), top: await buildHotspots(ctx, 3),
    thresholds: await verifyThresholds(ctx), wide: deriveThresholds(metrics, { upperPercentile: 0.5 }),
  });
}

const sibling = (anchor, layer, references, name = "f") => ({ anchor, name, layer, ...(references === undefined ? {} : { references }) });
const precedents = [
  [],
  [sibling("b", "third_party", 9), sibling("a", "lib", 0)],
  [sibling("b", "SRC", 1), sibling("a", "app", 5)],
  [sibling("b", null, 1), sibling("a", "lib", 1)],
  [sibling("b", "src", 1), sibling("a", "src"), sibling("c", "src", 1)],
  [sibling("a", "src", 1, "z"), sibling("a", "src", 1, "y")],
  [sibling("\ue000", "src", 1), sibling("\ud83d\ude00", "src", 1)],
  [sibling("b", "node_modules", 3), sibling("a", "vendor", 2)],
  [sibling("a", "example", 0), sibling("b", "examples", 0), sibling("c", "sample", 0), sibling("d", "samples", 0)],
].map(siblings => ({ siblings, pick: pickPrecedent(siblings) ?? null }));

const landings = [];
for (const [hints, layers, known] of [
  [["b", "a", "b"], { a: "src" }, {}],
  [["x"], { x: "" }, {}],
  [["x"], { x: "src" }, { x: [sibling("s", null, 0)] }],
  [["x"], {}, { x: [sibling("s", "app", 0)] }],
  [[], {}, {}],
  [undefined, { "\ue000": "src" }, {}],
]) {
  const detected = ["\ue000", "\ud83d\ude00", "z", "z"];
  landings.push({
    ...(hints ? { hints } : {}), layers, known, detected,
    expected: await resolveLanding({ description: "", domainHints: hints }, async () => detected,
      { layerFor: domain => layers[domain] ?? null }, async domain => known[domain] ?? []),
  });
}

const percentiles = [];
for (const values of [[], [7], [1, 2], [0, 0, 1, 5, 100], Array.from({ length: 21 }, (_, i) => i * i)]) {
  for (const p of [0, 0.05, 0.5, 0.95, 1, -1, 2]) percentiles.push({ values, p, expected: percentile(values, p) });
}
const zero = Object.fromEntries(METRIC_KEYS.map(key => [key, 0]));
const flat = deriveThresholds([1, 2, 3].map(coupling => ({ anchor: String(coupling), ...zero, coupling })));
const flags = METRIC_KEYS.flatMap(key => [0, 2.9, 3].map(value => ({ key, value, expected: isFlagged(flat, key, value) })));

const bytes = JSON.stringify({
  tokens: texts.map(text => ({ text, expected: tokenizeRelevanceText(text) })),
  latin: words.map(text => ({ text, expected: latinTokensForKatakana(text) })),
  contexts, precedents, landings, percentiles, empty: deriveThresholds([]), flat, flags,
}) + "\n";
if (args.length) {
  assert.equal(readFileSync(output, "utf8"), bytes);
} else {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, bytes);
}
console.log("supply", contexts.length, "contexts", tasks.length, "tasks", bytes.length, "bytes");
