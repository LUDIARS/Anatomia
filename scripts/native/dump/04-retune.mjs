// Node 22 reference for independent domain calculations. Completions are local transcripts.
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import * as stats from "../../../dist/domains/retune/graph-stats.js";
import * as ops from "../../../dist/domains/retune/taxonomy-ops.js";
import * as grouping from "../../../dist/domains/retune/grouping.js";
import * as helpers from "../../../dist/domains/retune/llm.js";
import * as prompts from "../../../dist/domains/retune/prompts.js";
import * as steps from "../../../dist/domains/retune/steps.js";
import { gatherPurpose, gatherSpecHeadings } from "../../../dist/domains/retune/gather.js";
import { loadTaxonomyResolver } from "../../../dist/domains/retune/load-taxonomy.js";
import { loadTaxonomy, saveTaxonomy } from "../../../dist/domains/retune/taxonomy-store.js";
import { screensToDomainPlan, summarizeScreens, persistScreenGraph } from "../../../dist/domains/retune/screens.js";
import { loadState, saveState, recordPass } from "../../../dist/domains/retune/state.js";
import { renderTaxonomyMd, ONTOLOGY_DIR_REL } from "../../../dist/domains/retune/register.js";
import { reviewFeedbackNotes } from "../../../dist/domains/retune/pipeline.js";
import { buildFocusedTestingFacts } from "../../../dist/domains/focused-testing.js";

const args = process.argv.slice(2);
if (args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: node scripts/native/dump/04-retune.mjs [--check]");
}
if (process.versions.node.split(".")[0] !== "22") throw new Error("Use Node 22");
const output = resolve(import.meta.dirname, "../../../native/tests/golden/04");
if (!args.length) mkdirSync(output, { recursive: true });
function emit(file, data) {
  const bytes = Buffer.from(JSON.stringify(data, null, 2) + "\n");
  const path = join(output, file);
  if (!args.length) writeFileSync(path, bytes);
  else if (!readFileSync(path).equals(bytes)) throw new Error("Mismatch " + file);
  console.log(file, bytes.length);
}
async function diagnostic(task) {
  try { await task(); } catch (error) { return error.message; }
  throw new Error("expected a diagnostic");
}

const project = "Observatory";
const nodes = [
  ["src/a", "read", 4], ["src/a", "rise", 6], ["src/a", "draw", 4],
  ["src/a", "pan", 2], ["src/a", "zoom", 1], ["src/a", "tilt", 0],
  ["src/b", "write", 17], ["src/c", "store", 1.5], ["src/other", "listen", 1],
  ["src/extra", "update", 1], ["src/δ", "tick", 0],
].map(([dir, name, size], i) => ({
  id: String(i), name, relPath: dir + "/" + name + ".ts", dir, cyclomatic: size, fanIn: 0, fanOut: 0,
  coupling: 0, size: stats.nodeSize(size, 0, 0),
}));
const dirs = stats.dirStats(nodes);
const membership = {
  version: 1, project, iterations: 1, domains: [
    { name: "view", description: "", modules: [
      { name: "symbol", description: "", paths: [""], names: ["^read$", "", "(", "draw"] },
      { name: "bucket", description: "Wide", paths: ["src", "x["] },
      { name: "specific", description: "Narrow", paths: ["src/a", "src/c", "δδ"] },
    ] },
    { name: "events", description: "Record", modules: [
      { name: "tie", description: "Same score", paths: ["src/a", "abc", "😀"] },
      { name: "alias", description: "", paths: ["src/a", "src/b"], names: ["draw", "rise"] },
    ] },
  ], unassigned: { count: 2, sample: ["note", "text"] },
};
const probes = [...nodes.map(n => [n.relPath, n.name]), ["x[/f", ""], ["file", "("],
  ["file", "a("], ["file", "read"], ["δδabc", ""], ["standalone", "other"]];
const resolveModule = grouping.moduleResolver(membership);
const merged = structuredClone(membership);
ops.mergeModules(merged, "view", "joined", "", ["Specific", "symbol", "bucket"]);
const reserved = { ...membership, domains: [...membership.domains, { name: " UNASSIGNED ", modules: [] }] };
const samples = ["École Ａbc １２", "Ångström", "　日本語 ", " 𝕋est - ☄ x ", "", "Ω", "a...b", "ﬃ"];
const paths = ["src/a.b[0]///", "lib\\foo+bar\\", "$^{}.|()?*[]\\", "", "/"];
emit("taxonomy.json", {
  nodes, dirs, size: stats.nodeSize(2.5, 3, 4),
  split: [-1, 0, 0.5, 0.7, 1, 2].map(p => [p, stats.classifyBySize(nodes, p)]),
  names: samples.map(value => [value, ops.kebab(value)]),
  paths: paths.map(value => [value, ops.escapeRegex(value), ops.pathPatternForDir(value)]),
  membership, defs: grouping.taxonomyToDomainDefs(membership),
  matches: probes.map(([path, name]) => [path, name, grouping.assignNodeToModule(membership, path, name), resolveModule(path, name)]),
  counts: [...ops.moduleNodeCounts(membership, nodes)], merged,
  invalid: await diagnostic(() => grouping.taxonomyToDomainDefs(reserved)),
  markdown: renderTaxonomyMd(membership), ontologyDir: ONTOLOGY_DIR_REL,
});

const transcripts = [
  '```json\n{"domains":[{"name":"Sky View","description":"Display","moduleHints":{"name":"chart","description":"Stars"}},{"name":"Archive","description":21}]}\n```',
  'Here: {"assignments":[{"dir":"src/a","domain":"Archive","module":"ignored"},{"dir":"src\\\\a","domain":"Sky View","module":"Chart","confidence":0.3},{"dir":"src/b","domain":"Sky View","module":"disk","confidence":0.5},{"dir":"src/c","domain":"Sky View","module":"Logs","confidence":"unknown"},{"dir":"src/other","domain":"unknown","module":"orphan"},{"dir":"src/extra","domain":"Archive","module":""}]} OK',
  '{"groups":[{"domain":"Sky View","module":"user input","description":"Events","dirs":["src/other","src/other"]},{"module":"Archive","dirs":"src\\\\extra"}]}',
  '{"subdomains":[{"name":"Display","modules":["CHART","chart","missing"]},{"name":"Store","modules":["disk","logs","chart"]},{"name":"Empty","modules":[]}]}',
  '{"merges":[{"domain":"Store","into":"IO","description":"events","modules":["logs","disk"]},{"domain":"Display","into":"never","modules":["chart","archive"]}]}',
];
const review = {
  domains: [
    { domain: "sky-view", internalEdges: 1, boundaryEdges: 3, cohesion: 0.125 },
    { domain: "store", internalEdges: 0, boundaryEdges: 0, cohesion: null },
    { domain: "other", internalEdges: 2, boundaryEdges: 2, cohesion: 0.5 },
  ],
  boundaryDrift: [
    { name: "tick", file: "a.ts", line: 3, domain: "other", suggested: "sky-view",
      votes: [{ domain: "sky-view", count: 3 }, { domain: "other", count: 1 }] },
    { name: "log", file: "b.ts", line: 0, domain: "store", suggested: "other", votes: [] },
  ],
  overlap: [{ name: "sum", file: "c.ts", line: 2, domains: ["store", "sky-view"] }],
};
const calls = [];
const llm = async prompt => {
  const raw = transcripts[calls.length];
  if (!raw) throw new Error("Unexpected completion");
  calls.push({ prompt, raw });
  return raw;
};
const evidence = { project, purpose: "Star charts", specHeadings: ["Stars", "Orbit"], dirs, screens: ["Map", "Detail"] };
const first = await steps.step1Domains(llm, evidence);
const { skeleton } = first;
const second = await steps.step2Assign(llm, { skeleton, dirs });
const assembly = steps.assembleFromAssignments(project, skeleton, second.assignments, dirs);
const taxonomy = structuredClone(assembly.taxonomy);
const third = await steps.step3Group(llm, { skeleton, leftovers: assembly.leftovers });
const covered = [...steps.applyGroups(taxonomy, third.groups)];
const grouped = structuredClone(taxonomy);
const fifth = await steps.step5Split(llm, taxonomy, 3, review);
const split = structuredClone(taxonomy);
const sixth = await steps.step6Merge(llm, taxonomy, nodes, 3, review);
const skipped = [
  await steps.step3Group(llm, { skeleton, leftovers: [] }),
  await steps.step5Split(llm, taxonomy, 5),
  await steps.step6Merge(llm, taxonomy, nodes, 0),
];
const state = recordPass({ version: 1, project, iterations: 0, history: [] }, membership, "2020-01-01T00:00:00Z");
const extended = { ...review, boundaryDrift: Array(21).fill(review.boundaryDrift[0]) };
const limits = prompts.step1Prompt({ project, purpose: "😀".repeat(1501), dirs: Array(41).fill(dirs[0]),
  specHeadings: Array(61).fill("h"), screens: Array(31).fill("s") });
const invalid = [];
for (const raw of ["null", '{"domains":{"name":42}}', '{"domains":{"moduleHints":{"name":true}}}']) {
  invalid.push([raw, await diagnostic(() => steps.step1Domains(async () => raw, evidence))]);
}
const invalidMerge = '{"merges":[{"domain":"store","into":"would-change","modules":["disk","logs"]},{"into":2}]}';
const rejected = structuredClone(split);
const mergeError = await diagnostic(() => steps.step6Merge(async () => invalidMerge, rejected, nodes, 3));
const omitted = '{"assignments":[{"dir":5,"module":false},{"module":0},{"module":""}]}';
emit("retune.json", {
  invalid, invalidMerge, mergeError, rejected, omitted,
  omittedResult: await steps.step2Assign(async () => omitted, { skeleton, dirs }),
  evidence, calls, review, first, second, assembly, third, covered, grouped, fifth, split, sixth, taxonomy,
  skipped, limits, notes: reviewFeedbackNotes(review), sampled: reviewFeedbackNotes(extended),
  unassigned: grouping.unassignedNodes(taxonomy, nodes), state, next: recordPass(state, taxonomy),
  responses: await Promise.all(['```json\n{"x":"a } b"}\n```', '   ```\n[1,2]\n``` ', 'preface [{"s":"\\\"]"}] tail', 'text {"one":{"two":2}} end',
    "false", "null", '"yes"', "no json here", "x" + "🪐".repeat(270), "{bad}", "", "text {", "[", "undefined",
    '[1,]', '[,]', '[1 x]', '[1', '{"a":1', '{"a":1,}', '{"a" 1}', '{"x":', '{"a":[],"b":}',
    '{"k":"a\\g"}', '{"k":"é', '[-]', '[1.', '1e', '[01]', '[object Object]', 'Infinity', '-Infinity',
    '{"value":"123456789","bad":nope}', '{"x":"\\u0F"}', 'true false', '{"z":1,"12":4,"2":"two","01":0}',
    '[{\r\n"😀":1,\r\n}]', '"foo\\', '"\\u', '1e-', 'f0', 't"', '{"n":1,"n":2}',
  ].map(async raw => {
    const stripped = helpers.stripFence(raw);
    const extracted = helpers.extractJson(raw);
    try {
      const value = await helpers.callLlmJson(async () => raw, "fixture");
      return { raw, stripped, extracted, value, array: helpers.asArray(value) };
    } catch (error) { return { raw, stripped, extracted, errorUtf8: Buffer.from(error.message, "utf8").toString("utf8") }; }
  })),
});

const fn = (id, name, file, line, params = []) => ({
  id, name, signature: name + "()", params, sourceRange: { start: { line }, filePath: "/project/" + file },
});
const ctx = {
  repoPath: "/project",
  files: [{ types: [{ name: "Sky", fields: [{ name: "size", type: "number" }, { name: "Écart", type: null }] }] },
    { types: [{ name: "Sky", fields: [{ name: "size", type: "int" }, { name: "αSize", type: "float" }] }] }],
  functions: [
    { ...fn("1", "applyMap", "a.ts", 2, [{ name: "size", type: null }, { name: "color", type: "string" }]),
      enclosingType: "Sky", bodyAst: { text: "await inputValue" } },
    fn("2", "paint", "a.ts", 0), fn("3", "orbit", "b.CPP", 3), fn(null, "skip", "a.ts", 5),
  ],
  domains: [{ domain: "display", implementors: ["1", "missing", "2"] }, { domain: "data", implementors: ["3"] },
    { domain: "empty", implementors: ["unknown"] }],
};
const policy = { domain: "display", priority: "medium", risks: [], rationale: "chart",
  variables: [{ pattern: "size", priority: "low" }, { pattern: "Siz", priority: "high" }, { pattern: "éc", priority: "critical" }] };
const policies = [policy, { domain: "data", priority: "critical", risks: [], variables: [] },
  { domain: "data", priority: "low", risks: ["contract", "boundary"], variables: [] },
  { domain: "data", priority: "low", risks: [], variables: [] }];
const failures = [{ ...policy, domain: "unknown" }, { ...policy, domain: "empty" }, { ...policy, domain: "data" }];
emit("focused.json", {
  ctx, policies, facts: buildFocusedTestingFacts(ctx, policies),
  failures: await Promise.all(failures.map(async request =>
    [request, await diagnostic(() => buildFocusedTestingFacts(ctx, [request]))])),
});

// Exercise the public persistence functions on a private repository. No detector or provider runs.
async function artifacts(root) {
  const docs = {
    "README.md": "目的\r\n", "DESIGN.md": "Design 🌠\n",
    "spec/feature/z.md": "#\tTitle\r\n## One\n###　Two \n#### Ignore\n# Three\n# Four",
    "spec/feature/a.md": " # ignore\n#No\n##   \n# Next\n",
    "spec/feature/other.MD": "# wrong case", "spec/feature/empty.md": "",
  };
  mkdirSync(join(root, "spec/feature"), { recursive: true });
  for (const [file, content] of Object.entries(docs)) writeFileSync(join(root, file), content);
  const purpose = await gatherPurpose(root);
  const headings = await gatherSpecHeadings(root);
  const screens = Array.from({ length: 7 }, (_, i) => ({
    name: "View" + i, file: ["ui/[a].tsx", "ui/😀.tsx", "ui/\ue000.tsx"][i % 3],
    line: i + 1, kind: "page", stack: "web", ...(i ? {} : { route: "/home" }),
    contains: i ? [] : ["Menu", "Exit"], ...(i ? {} : { containsQualified: ["ui/Menu.tsx#Menu"] }),
    navigatesTo: i ? [] : ["Login"], reason: "route", domains: ["view"],
  }));
  screens.push({ name: "Login", file: "", line: 0, kind: "scene", stack: "unity", route: "Login",
    contains: [], navigatesTo: [], reason: "scene", domains: [] });
  screens.push({ name: "Menu", file: "ui/menu+.cpp", line: 1, kind: "menu", stack: "native",
    contains: [], navigatesTo: [], reason: "class", domains: [] });
  const graph = { screens, summary: { total: screens.length, byStack: { web: 7, unity: 1, native: 1 },
    byKind: { page: 7, scene: 1, menu: 1 }, edges: 3 } };
  const plan = screensToDomainPlan(graph);
  const original = { ...membership, domains: [...membership.domains, plan] };
  const { written } = await saveTaxonomy(root, original);
  const loaded = await loadTaxonomy(root, project);
  const resolver = await loadTaxonomyResolver(root);
  const screenPath = await persistScreenGraph(root, project, graph);
  const at = "2026-06-22T00:00:00Z";
  await saveState(root, recordPass(await loadState(root, project), loaded, at));
  const files = Object.fromEntries([...written, screenPath, ".anatomia/retune-state.json"]
    .map(file => [file, readFileSync(join(root, file), "utf8")]));
  const lookups = [...probes, ["ui/[a].tsx", "View0"]].map(([path, name]) => [path, name, resolver(path, name)]);
  const taxFile = join(root, "spec/data", project + ".taxonomy.json");
  const failures = [];
  for (const value of [reserved, { domains: [null] }, { domains: [{ name: 2 }] }]) {
    writeFileSync(taxFile, JSON.stringify(value));
    failures.push([value, await diagnostic(() => loadTaxonomy(root, project))]);
  }
  return { docs, purpose, headings, graph, summary: summarizeScreens(graph), limited: summarizeScreens(graph, 2),
    loaded, written, lookups, screenPath, at, files, failures };
}
const scratch = mkdtempSync(join(tmpdir(), "anatomia-retune-"));
try {
  emit("artifacts.json", await artifacts(scratch));
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
