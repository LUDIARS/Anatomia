// @spec feature: 決定的コード構造レビュー
// Run after npm run build. Every expected value comes from the Node review and branch modules.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative, resolve } from "node:path";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
// An operator plugin directory would replace the ontology of every sample.
delete process.env.ANATOMIA_PLUGIN_DIR;

const { analyze } = await import("../../../dist/core.js");
const { InMemoryCodeGraph } = await import("../../../dist/graph/in-memory.js");
const { domainsDir, loadEditableDomains } = await import("../../../dist/domains/authoring/index.js");
const { loadProgramDomainConfig } = await import("../../../dist/domains/program/index.js");
const { buildSpecLinks } = await import("../../../dist/domains/spec-links.js");
const { computeMetrics } = await import("../../../dist/supply/metrics.js");
const review = await import("../../../dist/review/index.js");
const { buildComplexitySnapshot } = await import("../../../dist/review/complexity-snapshot.js");
const { buildDualLayerReview } = await import("../../../dist/review/dual-layer-gate.js");
const { computeBranchDiff } = await import("../../../dist/branch/diff.js");
const git = await import("../../../dist/branch/git.js");

const output = resolve(import.meta.dirname, "../../../native/tests/golden/09");
const domain = (name, pathPattern, extra = {}) => ({
  name, description: name, presetRules: [], templateRules: [], membership: [{ pathPattern }], ...extra,
});
const forbidden = (callerPattern, calleePattern) => ({
  preset: "forbiddenCall", params: { callerPattern, calleePattern, by: "path", kind: "calls" },
});
const json = value => JSON.stringify(value, null, 2) + "\n";

// Two domains overlap in shared.ts, a policy is broken, `stray` sits in the wrong domain by its
// calls, a factory is a declared entry, and one file repeats a function of another.
const shop = {
  "src/ui/panel.ts": `import { total, tax } from "../core/model.js";
import { clamp } from "../shared/util.js";
export function draw(n: number): number { return clamp(total(n)) + tax(n); }
export function layout(n: number): number { return draw(n) + draw(n + 1); }
export function stray(n: number): number { return total(n) + tax(n); }
export const onReady = (list: number[]) => list.map(layout);
`,
  "src/core/model.ts": `import { layout } from "../ui/panel.js";
import { clamp } from "../shared/util.js";
export function total(n: number): number { return tax(n) + clamp(n); }
export function tax(n: number): number { return n > 10 ? total(n - 10) : n; }
export function report(n: number): number { return layout(n); }
export class Ledger { post(n: number): number { return total(n); } main(): number { return 1; } }
`,
  "src/shared/util.ts": `export function clamp(n: number): number { return n < 0 ? 0 : n; }
export function unused(n: number): number { return n * 2; }
export function createClock() { return { tick() { return 1; }, reset() { return 0; } }; }
export function main(): number { return 0; }
`,
  "src/copy/util.ts": `export function clamp(n: number): number { return n < 0 ? 0 : n; }
export function twice(n: number): number { return n * 2; }
export function 合計(値: number): number { return 値 + 1; }
`,
  "tools/scratch.ts": "export function scratch(): number { return 3; }\nexport function self(): number { return self(); }\n",
  "spec/domains/shop.json": json([
    domain("ui", "/ui/", { specRefs: ["画面", "Panel"] }),
    domain("core", "/core/", { specRefs: ["Model"], presetRules: [forbidden("/core/", "/ui/")] }),
    domain("shared", "/(shared|copy)/", { specRefs: ["b", "a"] }),
    domain("everything", "/shared/"),
    { name: "no-core-to-ui", role: "policy", description: "core/ must not call ui/", templateRules: [],
      presetRules: [forbidden("/core/", "/ui/"), { preset: "noCycle", params: {} }] },
  ]),
  "spec/feature/model.md": "---\ntype: feature\ntitle: Model\n---\n# Model\n\nThe total is taxed in `src/core/model.ts`.\n\n## 画面\n\nThe panel draws it.\n",
  ".anatomia/entrypoints.json": json({ include: [{ namePattern: "^(createClock|report)$" }, { pathGlob: "tools/**" }], exclude: [{ namePattern: "^self$" }] }),
  ".anatomia/layers.json": json({ mergeCouplingThreshold: 1, order: ["domain", "presentation"], layers: [
    { glob: "src/core/**", layer: "domain" }, { glob: "src/ui/**", layer: "presentation" }, { glob: "src/shared/**", layer: "kernel" },
  ] }),
};
const unity = {
  "ProjectSettings/ProjectVersion.txt": "m_EditorVersion: 2021.3.0f1\n",
  "Assets/Player.cs": `class BaseBehaviour : MonoBehaviour {}
interface IWeapon { void Fire(); }
class Sword : IWeapon { public void Fire() { Hit(); } void Hit() {} }
class Shape { public virtual int Area() { return 0; } }
class Square : Shape { public override int Area() { return 4; } }
class Player : BaseBehaviour {
  IWeapon weapon;
  void Update() { weapon.Fire(); Measure(new Square()); }
  int Measure(Shape shape) { return shape.Area(); }
  void Helper() {}
}
`,
};
const native = {
  "src/a.cpp": "struct Base { virtual void run(); };\nstruct Left : Base { void run() override { step(); } void step() { run(); } };\nvoid drive(Base* b) { b->run(); }\nint main() { drive(nullptr); missing(); return 0; }\n",
  "src/b.cpp": "int helper() { return 42; }\nvoid pong();\nvoid ping() { pong(); }\nvoid pong() { ping(); }\n",
  "src/c.cpp": "int helper() { return 42; }\nint  helper2() { return helper(); }\n",
  ".anatomia/layers.json": json({ mergeCouplingThreshold: 2, allow: { z: ["a"], a: [] }, layers: [
    { glob: "src/a.cpp", layer: "z" }, { glob: "src/b.cpp", layer: "a" },
  ] }),
  ".anatomia/entrypoints.json": "{ broken",
};
// Calls that only reach their target through a base class or an interface.
const dispatch = {
  "src/base.ts": `export class Base { run() { return 1; } idle() { return 0; } }
export class Derived extends Base { run() { return 2; } idle() { return 1; } }
export abstract class Shape { abstract area(): number; }
export class Square extends Shape { area() { return 4; } side() { return 2; } }
export function drive(base: Base, shape: Shape, other: unknown) { return base.run() + shape.area() + other.idle(); }
export function start() { return drive(new Derived(), new Square(), 1); }
`,
};
const empty = { "README.md": "# Nothing\n" };
const brokenLayers = { "src/a.ts": "export function a() { return 1; }\n", ".anatomia/layers.json": json({ layers: 1 }) };

const scratch = mkdtempSync(join(tmpdir(), "anatomia-review-"));
const files = {};
let count = 0;
function save(root, tree) {
  for (const [path, bytes] of Object.entries(tree)) {
    mkdirSync(dirname(join(root, path)), { recursive: true });
    writeFileSync(join(root, path), bytes);
  }
}
const failure = error => ({ error: error instanceof Error ? error.message : String(error) });
const attempt = async run => { try { return await run(); } catch (error) { return failure(error); } };

// Only the root of the sample, and the provisional ids hashed from it, vary between machines.
const masked = (value, root) => JSON.parse(JSON.stringify(value).replaceAll(JSON.stringify(root).slice(1, -1), "<ROOT>")
  .replace(/provisional-[0-9a-f]{24}/g, "provisional-<HASH>"));

async function reports(ctx) {
  const definitions = await loadEditableDomains(domainsDir(ctx.repoPath), { skipInvalid: true });
  const membership = new Map((ctx.domains ?? []).map(d => [d.domain, d.implementors]));
  const metrics = await computeMetrics(ctx.graph, membership);
  const rows = [];
  for (const options of [{}, { topHotspots: 2, maxList: 1 }, { topHotspots: 1.5, maxList: 0.5 }]) {
    const report = await review.buildReview(ctx, options);
    const domains = await review.buildDomainReview(ctx, {
      maxList: options.maxList, driftRounds: options.maxList === 1 ? 0 : undefined,
      domainDefs: definitions, uxCriticalDomains: ["ui", "missing"],
    });
    rows.push({ options, report, text: review.formatReview(report), domains, domainText: review.formatDomainReview(domains) });
  }
  const byLayer = await attempt(async () => {
    const report = await review.buildDomainReviewByLayer(ctx, rows[0].domains, await loadProgramDomainConfig(ctx.repoPath));
    return { report, text: review.formatDomainReviewByLayer(report) };
  });
  const names = ctx.functions.map(fn => fn.id);
  // Relative sources, so that the changed paths can name them on every machine.
  const clauses = (ctx.specClauses ?? []).map(clause => ({ ...clause, sourceFile: relative(ctx.repoPath, clause.sourceFile) }));
  const documents = [...new Set(clauses.map(clause => clause.sourceFile))];
  const gates = [];
  for (const [mode, changedPaths, owned] of [
    ["advisory", ["spec/feature/model.md", "src/core/model.ts"], 2],
    ["enforced", ["./" + documents.join().replaceAll("/", "\\"), "src/core/model.ts"], 0],
    ["advisory", documents, 1],
    ["enforced", ["package-lock.json"], names.length],
    ["enforced", [], names.length],
  ]) {
    gates.push({ mode, changedPaths, owned, result: await attempt(() => buildDualLayerReview({
      repoPath: ctx.repoPath, sourceRevision: "worktree", functions: ctx.functions,
      changedAnchors: new Set(names), businessOwnedAnchors: new Set(names.slice(0, owned)), changedPaths,
      specClauses: clauses, businessDomains: definitions, mode,
    })) });
  }
  return { rows, byLayer, gates, complexity: buildComplexitySnapshot(ctx.repoPath, ctx.functions, metrics),
    specLinks: await buildSpecLinks(ctx) };
}

async function repository(name, tree) {
  const root = join(scratch, name);
  mkdirSync(root);
  save(root, tree);
  const ctx = await analyze(root, { quiet: true });
  count += ctx.functions.length;
  return { name, tree, expected: masked(await reports(ctx), root) };
}

// The propagation on hand-made graphs: ties, propagated labels and self-calls.
async function drifts() {
  const samples = [
    ["crossing", ["x1", "x2", "x3", "y1", "y2", "y3"], [["x1", "x2"], ["y1", "y2"], ["y2", "y3"], ["x3", "y1"], ["y2", "x3"]],
      [["X", ["x1", "x2", "x3"]], ["Y", ["y1", "y2", "y3"]]]],
    ["propagated", ["p1", "p2", "q1", "q2", "q3", "w1", "w2"], [["p1", "p2"], ["q1", "q2"], ["q2", "q3"], ["q1", "w1"], ["q3", "w1"], ["w1", "w2"], ["p2", "w1"], ["p2", "w2"]],
      [["shell", ["p1", "p2"]], ["core", ["q1", "q2", "q3"]]]],
    ["shared", ["m", "m1", "n1", "n2"], [["m", "n1"], ["m", "n2"], ["n1", "n2"], ["m", "m"]], [["N", ["m", "n1", "n2"]], ["M", ["m", "m1"]]]],
    ["utf16", ["a", "b", "c"], [["a", "b"], ["a", "c"]], [["\ue000", ["a"]], ["😀", ["b", "c"]], ["policy", ["a"], "policy"]]],
    ["dangling", ["a"], [["a", "gone"], ["a", "lost"]], [["here", ["a"]], ["there", ["gone", "lost"]]]],
    ["empty", ["a"], [], []],
  ];
  const rows = [];
  for (const [name, ids, links, owners] of samples) {
    const point = { line: 0, column: 0 };
    const nodes = ids.map(id => [id, { id, name: id, kind: "function", sourceRange: { start: point, end: point, filePath: id + ".ts" } }]);
    const edges = links.map(([from, to]) => ({ from, to, kind: "calls" }));
    const adjacency = new Map(), reverseAdjacency = new Map();
    for (const edge of edges) {
      adjacency.set(edge.from, [...(adjacency.get(edge.from) ?? []), edge]);
      reverseAdjacency.set(edge.to, [...(reverseAdjacency.get(edge.to) ?? []), edge]);
    }
    const domains = owners.map(([domain, implementors, role]) => ({ domain, implementors, violations: [], conforms: true, ...(role ? { role } : {}) }));
    const graph = { nodes, edges, adjacency: [...adjacency], reverseAdjacency: [...reverseAdjacency] };
    const query = new InMemoryCodeGraph({ nodes: new Map(nodes), edges, adjacency, reverseAdjacency });
    const context = { repoPath: "drift", files: [], functions: [], graph, domains };
    for (const rounds of [undefined, 0]) {
      rows.push({ name, context, rounds, expected: await review.detectBoundaryDrift(query, domains, { rounds }) });
    }
  }
  return rows;
}

async function baselines(root) {
  const ctx = await analyze(root, { quiet: true });
  const report = await review.buildReview(ctx);
  const file = join(scratch, "baseline.json");
  await review.saveBaseline(file, report);
  const saved = readFileSync(file, "utf8");
  const first = JSON.parse(saved);
  const texts = [saved, json({ violations: first.violations.slice(0, 1), cycles: [1, null, ...first.cycles] }),
    "{}", "null", "[]", "7", "{ broken", "\ufeff{}", json({ violations: null, structuralDup: "a😀", cycles: [] }),
    ...[5, 1.5, true, false, {}].map(violations => json({ violations }))];
  const rows = [];
  for (const text of texts) {
    writeFileSync(file, text);
    const result = await attempt(async () => {
      const { violations, structuralDup, cycles, domainCoupling, summary } = review.applyBaseline(report, await review.loadBaseline(file));
      return { violations, structuralDup, cycles, domainCoupling, summary };
    });
    rows.push({ text, result: masked(result, root) });
  }
  const failures = [];
  for (const path of ["missing/baseline.json", "."]) {
    failures.push({ path, ...masked(await attempt(() => review.saveBaseline(join(scratch, path), report)), scratch) });
  }
  return { saved: masked(saved, root), rows, failures };
}

function proposals() {
  const target = (stableId, file, line) => ({ stableId, file, line });
  const signal = (rule, action, targets, value, threshold, detail) => ({
    rule, action, targets, evidence: { metric: "cohesion", value, threshold, detail },
    impactRadius: { codeSymbols: targets.length, modules: 1, domains: 0 },
  });
  const signals = [
    signal("low-cohesion", "split-module", [target("b", "b.ts", 3), target("a", "a.ts", 9), target("a", "a.ts", 2)], 0.25, 0.5, "x"),
    signal("low-cohesion", "split-module", [target("a", "z.ts", 1), target("b", "b.ts", 1)], 0.125, 0.5, "y"),
    signal("misfit", "move", [target("関数", "a.ts", 1)], 3, 2, ""), signal("cycle", "break-cycle", [], 1, 0, "c"),
    signal("structural-dup", "dedupe", [target("a", "a.ts", 1)], 2, 2, "d"), signal("layer-violation", "layer-fix", [target("a", "a.ts", 1)], 1e21, 0.1, "e"),
  ];
  return { signals, expected: review.buildRefactoringProposals(signals), ids: signals.map(review.refactoringProposalId) };
}

const complexity = [[], [1], [1, 1, 2], [5, 5, 5], [1, 2, 3, 4, 100], [0, 0], [3, 3, 4]].map(values => (
  { values, expected: review.summarizeComplexity(values.map(cyclomatic => ({ cyclomatic }))) }));

const fixed = "2026-01-02T03:04:05Z";
const gitEnv = { GIT_CONFIG_GLOBAL: "/dev/null", GIT_CONFIG_NOSYSTEM: "1", GIT_AUTHOR_DATE: fixed, GIT_COMMITTER_DATE: fixed,
  GIT_AUTHOR_NAME: "Fixture", GIT_COMMITTER_NAME: "Fixture", GIT_AUTHOR_EMAIL: "fixture@example.invalid", GIT_COMMITTER_EMAIL: "fixture@example.invalid" };
const commit = message => ({ git: ["commit", "-qam", message] });
const init = branch => ({ git: ["init", "-q", "--initial-branch=" + branch, "--object-format=sha1"] });
const addAll = { git: ["add", "."] };
const before = {
  "src/a.ts": "export function alpha(x: number): number { return x + 1; }\nexport function beta(): void {}\n",
  "src/gone.ts": "export function gone(): number { return 1; }\n", "src/note.ts": "// one\nexport const n = () => 1;\n",
  "src/types.d.ts": "export declare function typed(): void;\n", "src/m.hpp": "int m(int x) { return x; }\r\nint k() { return 1; }\r\n",
  "src/日本.ts": "export function wide(): number { return 1; }\n", "doc.md": "x\n",
};
const after = {
  "src/a.ts": "export function alpha(x: number): number { let y = x * 2; return y + 1; }\nexport function beta(): void {}\nexport function gamma(): number { return 42; }\n",
  "src/note.ts": "// two\nexport const n = () => 1;\n", "src/types.d.ts": "export declare function typed(): number;\n",
  "src/m.hpp": "int m(int x) { return x * 2; }\r\n", "src/日本.ts": "export function wide(): number { return 2; }\n",
  "src/new file.ts": "export function fresh(): number { return 7; }\nexport function fresh2(): number { return 7; }\n", "doc.md": "y\n",
  "src/broken.ts": "export function broken( { return 1; }\nfunction ok() { return 2; }\n",
};
const branches = [
  { name: "plain directory", steps: [{ write: before }] },
  { name: "unborn", steps: [{ write: before }, init("main")] },
  { name: "worktree changes", steps: [init("main"), { write: before }, addAll, commit("base"), { git: ["branch", "develop"] },
    { git: ["branch", "a/b"] }, { git: ["checkout", "-qb", "feature"] }, { write: after }, { remove: "src/gone.ts" }] },
  { name: "committed and moved base", base: "develop", steps: [init("main"), { write: before }, addAll, commit("base"), { git: ["checkout", "-qb", "feature"] },
    { write: after }, addAll, commit("change"), { git: ["checkout", "-q", "-b", "develop", "main"] }, { write: { "src/later.ts": "export function later() { return 1; }\n" } },
    addAll, commit("later"), { git: ["checkout", "-q", "feature"] }] },
  { name: "detached, no known base", steps: [init("topic"), { write: before }, addAll, commit("base"), { git: ["checkout", "-q", "--detach"] }] },
  { name: "missing base", base: "no-such-ref", steps: [init("main"), { write: before }, addAll, commit("base")] },
  // Domains, layers, a policy and documents change together.
  { name: "governed", base: "main", steps: [init("main"), { write: { ...shop, "src/ui/panel.ts": "export function draw(n: number): number { return n; }\n" } },
    { remove: "spec/feature/model.md" }, addAll, commit("base"), { git: ["checkout", "-qb", "feature"] },
    { write: { ...shop, "src/ui/__tests__/panel.test.ts": "export function checksPanel(): number { return 1; }\n" } }, addAll, commit("change")] },
  { name: "nothing changed", steps: [init("master"), { write: before }, addAll, commit("base")] },
];

async function branchCase({ name, base, steps }, index) {
  const root = join(scratch, "branch-" + index);
  mkdirSync(root);
  for (const step of steps) {
    if (step.write) save(root, step.write);
    if (step.remove) rmSync(join(root, step.remove));
    if (step.git) execFileSync("git", step.git, { cwd: root, env: { PATH: process.env.PATH, HOME: scratch, ...gitEnv } });
  }
  const ctx = await analyze(root, { quiet: true });
  const diff = { ...await computeBranchDiff(ctx, { base }), generatedAt: "<TIME>" };
  const resolved = await git.resolveBase(root, base);
  const from = resolved?.mergeBase ?? "HEAD";
  const paths = await git.changedFiles(root, from);
  // Enough repeated pathspecs to need several invocations.
  const many = Array.from({ length: 700 }, (_, i) => i % 350 ? "missing/" + i : "src/a.ts");
  const expected = masked({
    diff, current: await git.currentBranch(root), candidates: await git.listBranches(root), base: resolved,
    roots: await git.resolveRepoRoots(root), nested: await git.resolveRepoRoots(join(root, "src")), absent: await git.resolveRepoRoots(join(root, "absent")),
    paths, all: await git.branchDiffText(root, from), some: await git.branchDiffText(root, from, ["src/a.ts"]),
    many: await git.branchDiffText(root, from, many), file: await git.fileAtRef(root, from, "src/m.hpp"),
  }, root);
  const pr = masked(await Promise.all(["advisory", "enforced"].map(async dualLayerMode => {
    const report = await review.buildPrDiffReview(ctx, { base, dualLayerMode });
    return { ...report, generatedAt: "<TIME>", diff: { ...report.diff, generatedAt: "<TIME>" } };
  })), root);
  return { name, base, steps, expected, pr };
}

try {
  process.env.GIT_CONFIG_GLOBAL = "/dev/null";
  process.env.GIT_CONFIG_NOSYSTEM = "1";
  for (const [key, value] of Object.entries(process.env)) if (key.startsWith("GIT_DIR") || key.startsWith("GIT_WORK_TREE")) delete process.env[key];
  const samples = [];
  for (const [name, tree] of Object.entries({ shop, unity, native, dispatch, empty, brokenLayers })) samples.push(await repository(name, tree));
  const kinds = samples[0].expected.rows[0].report.summary;
  for (const key of ["violations", "hotspots", "cycles", "structuralDup", "domainCoupling", "orphans", "specGaps"]) assert.ok(kinds[key] > 0, key);
  assert.ok(samples[0].expected.rows[0].domains.summary.boundaryDrift > 0, "drift");
  assert.ok(samples[0].expected.gates.some(gate => gate.result.business.unownedClauses.length > 0), "clauses");
  assert.ok(new Set(samples.flatMap(sample => sample.expected.rows[0].report.dispatchReachable.map(item => item.via))).size >= 2, "dispatch");
  const data = {
    "review.json": { samples, drifts: await drifts(), baseline: await baselines(join(scratch, "shop")), proposals: proposals(), complexity },
    "review-branch.json": { env: gitEnv, cases: await Promise.all(branches.map(branchCase)) },
  };
  for (const [name, value] of Object.entries(data)) {
    const bytes = JSON.stringify(value) + "\n";
    if (args.length) {
      assert.equal(readFileSync(join(output, name), "utf8"), bytes, name);
    } else {
      mkdirSync(output, { recursive: true });
      writeFileSync(join(output, name), bytes);
    }
  }
  console.log("review", samples.length, "repositories", count, "functions", branches.length, "branch cases");
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
