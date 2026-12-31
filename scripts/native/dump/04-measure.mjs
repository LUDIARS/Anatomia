// Node 22 reference for the hash measurement helpers and one complete re-tune pass.
import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative, resolve } from "node:path";

const args = process.argv.slice(2);
const check = args[0] === "--check";
assert.deepEqual(args, check ? ["--check"] : []);
assert.equal(process.versions.node.split(".")[0], "22");
for (const key of Object.keys(process.env)) {
  if (/^(ANATOMIA_|RETUNE_)/.test(key)) delete process.env[key];
}
process.env.ANATOMIA_VESTIGIUM = "0";
const output = resolve(import.meta.dirname, "../../../native/tests/golden/04");
const measure = await import("../../../dist/dag/measure.js");
const { analyze } = await import("../../../dist/core.js");
const { summarizeNodes } = await import("../../../dist/domains/retune/graph-stats.js");
const { detectScreenPlan } = await import("../../../dist/domains/retune/screens.js");
const { runRetune, runRetuneOnContext } = await import("../../../dist/domains/retune/pipeline.js");

function emit(file, data) {
  const bytes = JSON.stringify(data, null, 1) + "\n";
  const path = join(output, file);
  if (check) assert.equal(readFileSync(path, "utf8"), bytes, file);
  else {
    mkdirSync(output, { recursive: true });
    writeFileSync(path, bytes);
  }
  console.log(file, bytes.length);
}

async function hashes() {
  const same = (category, name, base, variant) => ({ category, name, base, variant });
  const sameMeaning = [
    same("comment", "line", "int f(int a){ return a; }", "int f(int a){ // note 😀\n return a; }"),
    same("formatting", "spaces", "int f(int a){ return a+1; }", "int f( int a )\n{\n  return a + 1;\n}"),
    same("local_rename", "parameter", "int f(int a){ int b=a; return b; }", "int f(int x){ int y=x; return y; }"),
    same("comment", "changed", "int f(int a){ return a; }", "int f(int a){ return -a; }"),
  ];
  const structure = [
    { name: "operator", base: "int f(int a){ return a+1; }", variant: "int f(int a){ return a-1; }" },
    { name: "same", base: "int f(){ return 1; }", variant: "int f() { return 1; }" },
  ];
  const distinct = [["one", "int f(){ return 1; }"], ["", "int g(){ return 2; }"], ["two", "int f() { return 1; }"],
    ["three", "int g(){ return 2; }"], ["four", "int g(){return 2;}"]].map(([name, source]) => ({ name, source }));
  const sources = [
    ["cpp", "/* 😀 */ namespace N { struct S { S(){ go(); } int get() const { return 1; } }; }\nint get(){ return 2; }\nint get(int a){ return a; }"],
    ["typescript", "function shape(x: number): { a: number } { const f = (y: number) => { return y; }; return { a: f(x) }; }\nconst run = () => 1;\nclass K { get v() { return 1; } set v(x) { this.x = x; } }"],
    ["tsx", "export const View = () => { return <p title=\"語\">{x}</p>; };"],
    ["c_sharp", "class A { int F() => 1; int G() { return 2; } }"],
    ["cpp", "int only_declared();"],
  ];
  const picks = [[undefined, undefined], [undefined, 1], ["get", undefined], ["get", 1], ["get", 2], ["get", 9], ["shape", 0], ["v", 1], ["", 0], ["missing", 0]];
  const rows = [];
  for (const [lang, source] of sources) {
    for (const [name, occurrence] of picks) {
      const probed = await measure.insertBodyComment(source, lang, name, occurrence);
      rows.push({
        lang, source, name: name ?? null, occurrence: occurrence ?? null, probed,
        hash: await measure.hashNamedSnippet(source, lang, name, "src/a.x", occurrence),
        probedHash: probed && await measure.hashNamedSnippet(probed, lang, name, "src/a.x", occurrence),
        memory: await measure.hashNamedSnippet(source, lang, name, undefined, occurrence),
      });
    }
  }
  const missing = await measure.hashSnippet("int x;").catch(error => error.message);
  return {
    corpus: { sameMeaning, structure, distinct }, report: await measure.measureCorpus(sameMeaning, structure, distinct),
    empty: await measure.measureCorpus([], [], []), rows, missing,
    custom: await measure.insertBodyComment("int f(){}", "cpp", "f", 0, "// 語"),
  };
}

// Several directories with different weights, two screens and one file outside every module.
const files = {
  "README.md": "# Harbor\nTracks ships.\n",
  "spec/feature/harbor.md": "# Harbor\n## Berths\nShips wait for a berth.\n",
  "src/ui/HomePage.tsx": "import { Tide } from './TidePanel';\nexport function HomePage() { return <main><TidePanel /></main>; }\n",
  "src/ui/TidePanel.tsx": "export function TidePanel() { const t = readTide(); return <section>{t}</section>; }\n",
  "src/berth/plan.ts": "export function plan(a: number[]) { let n = 0; for (const x of a) { if (x > 1) n += weigh(x); else n -= 1; } return n; }\nexport function weigh(x: number) { return x > 9 ? round(x) : x; }\nexport function round(x: number) { return x | 0; }\n",
  "src/berth/queue.ts": "import { plan } from './plan';\nexport function queue(a: number[]) { return a.length ? plan(a) : 0; }\n",
  "src/tide/read.ts": "export function readTide() { return 3; }\nexport function smooth(a: number) { while (a > 1) a /= 2; return a; }\n",
  "src/log/log.ts": "export function log(m: string) { return m; }\n",
  "tools/港.ts": "export function build() { return 1; }\n",
};
const completions = [
  '{"domains":[{"name":"Berthing","description":"Ships and berths","moduleHints":[{"name":"plan","description":"Plans"}]},{"name":"Tides","description":"Water"}]}',
  '{"assignments":[{"dir":"src/berth","domain":"Berthing","module":"plan","confidence":0.9},{"dir":"src/ui","domain":"Tides","module":"panel","confidence":0.2},{"dir":"src/tide","domain":"Tides","module":"read","confidence":0.8}]}',
  '{"groups":[{"domain":"Tides","module":"journal","description":"Log","dirs":["src/log"]}]}',
  '{"subdomains":[{"name":"Water","modules":["read"]},{"name":"Journal","modules":["journal"]}]}',
  '{"merges":[{"domain":"Tides","into":"notes","description":"Small","modules":["read","journal"]}]}',
];
const reviewFindings = {
  domains: [{ domain: "tides", internalEdges: 1, boundaryEdges: 4, cohesion: 0.2 }],
  boundaryDrift: [{ name: "readTide", file: "src/tide/read.ts", line: 0, domain: "tides", suggested: "ui", votes: [{ domain: "ui", count: 1 }] }],
  overlap: [],
};

function contents(repo) {
  return Object.fromEntries(readdirSync(repo, { recursive: true, withFileTypes: true })
    .filter(entry => entry.isFile()).map(entry => relative(repo, join(entry.parentPath, entry.name)))
    .filter(path => !Object.hasOwn(files, path)).sort()
    .map(path => [path, readFileSync(join(repo, path), "utf8")]));
}

async function passes() {
  const repo = mkdtempSync(join(tmpdir(), "anatomia-pass-"));
  try {
    for (const [path, content] of Object.entries(files)) {
      mkdirSync(dirname(join(repo, path)), { recursive: true });
      writeFileSync(join(repo, path), content);
    }
    const recorder = () => {
      const calls = [], prompts = [];
      return { calls, prompts, llm: async prompt => {
        // Answer by the key which the prompt asks for, since a step may be skipped.
        const answer = completions.find(text => prompt.includes(/"\w+"/.exec(text)[0]));
        assert.ok(answer, prompt);
        calls.push(completions.indexOf(answer));
        prompts.push(prompt);
        return answer;
      } };
    };
    const masked = report => JSON.parse(JSON.stringify(report).replaceAll(repo, "<REPO>"));
    const ctx = await analyze(repo, { quiet: true });
    const nodes = await summarizeNodes(ctx);
    const screens = await detectScreenPlan(ctx);
    const runs = [];
    for (const [options, findings] of [
      [{ now: "2026-01-02T03:04:05.000Z", maxModulesPerDomain: 1, minNodesPerModule: 3 }, reviewFindings],
      [{ largePercentile: 0.2, now: "2026-01-03T03:04:05.000Z" }, undefined],
      [{ largePercentile: Number.NaN }, undefined],
    ]) {
      const { calls, prompts, llm } = recorder();
      const report = await runRetuneOnContext(ctx, { project: "harbor", llm, options, reviewFindings: findings });
      runs.push({ options, review: findings ?? null, calls, prompts, report: masked(report), files: contents(repo) });
    }
    const { calls, llm } = recorder();
    const whole = masked(await runRetune({ repoPath: repo, project: "again", llm, options: {} }));
    const failure = await runRetuneOnContext(ctx, { project: "harbor", llm: async () => "nothing" }).catch(error => error.message);
    return { files, completions, nodes, plan: screens.plan, runs, whole: { calls, report: whole }, failure };
  } finally {
    rmSync(repo, { recursive: true, force: true });
  }
}

emit("measure.json", await hashes());
emit("pass.json", await passes());
