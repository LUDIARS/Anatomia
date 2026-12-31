// Run after npm run build. Investigates a real analysis with different owners and options.
import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";

assert.equal(process.versions.node.split(".")[0], "22");
const check = process.argv[2] === "--check";
assert.deepEqual(process.argv.slice(2), check ? ["--check"] : []);
const root = resolve(import.meta.dirname, "../../..");
for (const key of Object.keys(process.env)) if (/^(ANATOMIA_|ANTHROPIC_|VESTIGIUM_)/.test(key)) delete process.env[key];
process.env.ANATOMIA_VESTIGIUM = "0";
process.env.ANATOMIA_LLM_BACKEND = "stub";
const { analyze } = await import("../../../dist/core.js");
const { investigateOrphanFunctions } = await import("../../../dist/domains/discovery/index.js");

const files = {
  "src/会計/price.ts": 'import { tax } from "./tax";\nexport function price(n: number) { return tax(n) + round(n); }\nfunction round(n: number) { return n; }\nexport function label(n: number) { return price(n); }\n',
  "src/会計/tax.ts": "export function tax(n: number) { return n; }\n",
  "src/stock/store.cpp": "namespace shop {\nclass Store {\npublic:\n  int count() { return size(); }\n  int size() { return 1; }\n};\nint total(Store& s) { return s.count(); }\n}\n",
  "src/one.ts": "export function b() { return 1; } export function a() { return b(); }\n",
  "Alone.cs": "namespace Shop { class Alone { int Only() { return 1; } } }\n",
};
const cases = [
  {}, { options: { minGroupFunctions: 1 } }, { options: { minGroupFunctions: 2, granularity: "class" } },
  { options: { granularity: "class" } }, { options: { minGroupFunctions: 100 } },
  { options: { minGroupFunctions: 0 } }, { options: { minGroupFunctions: 1.5 } }, { options: { minGroupFunctions: -1 } },
  { domains: [["owner", "semantic", [0, 1]], ["legacy", null, [2]], ["guard", "policy", [3, 4, 5]]] },
  { domains: [["owner", "semantic", [0, 1, 2, 3, 4, 5, 6, 7, 8, 9]]] },
  { unnamed: [0] }, { unnamed: [1, 2, 3, 5] }, { unshaped: [4] },
  ...["REPO", "repo/", "repo//", "./repo", "other", "", "r"].map(repoPath => ({ repoPath })),
];
const previous = process.cwd();
const base = mkdtempSync(join(tmpdir(), "anatomia-discovery-"));
try {
  process.chdir(base);
  for (const [name, text] of Object.entries(files)) {
    mkdirSync(dirname(join("repo", name)), { recursive: true });
    writeFileSync(join("repo", name), text);
  }
  const analyzed = await analyze("repo", { quiet: true });
  assert.equal(analyzed.functions.length, 10);
  const results = [];
  for (const row of cases) {
    const functions = analyzed.functions.map((fn, i) => ({ ...fn,
      ...(row.unnamed?.includes(i) ? { id: null } : {}), ...(row.unshaped?.includes(i) ? { signatureShape: "" } : {}) }));
    const domains = row.domains?.map(([domain, role, members]) => ({ domain, ...(role ? { role } : {}),
      implementors: members.map(i => functions[i].id), violations: [], conforms: true }));
    const context = { ...analyzed, functions, domains, repoPath: row.repoPath ?? analyzed.repoPath };
    try {
      results.push({ ...row, result: await investigateOrphanFunctions(context, row.options) });
    } catch (error) {
      results.push({ ...row, error: error.message });
    }
  }
  const output = JSON.stringify({ files, cases: results }, null, 1) + "\n";
  assert.ok(!output.includes(base));
  const target = join(root, "native/tests/golden/10/discovery.json");
  if (check) assert.equal(readFileSync(target, "utf8"), output);
  else {
    mkdirSync(dirname(target), { recursive: true });
    writeFileSync(target, output);
  }
  console.log(results.length, "orphan investigations");
} finally {
  process.chdir(previous);
  rmSync(base, { recursive: true, force: true });
}
