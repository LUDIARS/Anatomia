// @spec verify — 5 ゲート検証パイプライン
// @spec 着地点のみ（where）
// Run after npm run build. Every expected value comes from runCli() in src/adapters/cli.ts, over
// a small repository written here. "<root>" stands for its parent directory.
import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, readFileSync, realpathSync, rmSync, utimesSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { parseArgs, runCli } from "../../../dist/adapters/cli.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
const check = args.length === 1 && args[0] === "--check";
const hostReference = args.length === 2 && args[0] === "--host-reference" ? resolve(args[1]) : null;
assert.ok(!args.length || check || hostReference, "usage: 09-commands.mjs [--check|--host-reference <file>]");
const output = hostReference ?? resolve(import.meta.dirname, "../../../native/tests/golden/09/commands.json");
for (const key of Object.keys(process.env)) if (/^(ANATOMIA|ANTHROPIC|LUDIARS|CONCORDIA)_/.test(key)) delete process.env[key];
const root = mkdtempSync(join(realpathSync(tmpdir()), "anatomia-09-"));
process.env.ANATOMIA_HOME = join(root, "home");
process.env.VESTIGIUM_LOGS_DIR = join(root, "logs");

const item = (id, repo, domain, extra = {}) => ({
  id, dependsOn: [], uxCritical: false, repo, domain, status: "existing", responsibility: "会計", plannedPaths: ["src/cart.ts"],
  ownedPathPatterns: [], neededTypes: [], layer: null, dataDefs: [], duplicates: [], exemplar: null, ...extra,
});
const plan = (repos, items, extra = {}) => JSON.stringify({
  version: "plan-v2", task: "割引を足す", taskHash: "0123456789abcdef", generatedAt: "2026-01-01T00:00:00.000Z", repos,
  source: "deterministic", items, unresolved: [], questions: [], notes: [], layerWarnings: [], ...extra,
});
const deep = "(".repeat(520) + "1" + ")".repeat(520);
const diffOf = (path, line) => `diff --git a/${path} b/${path}\n--- a/${path}\n+++ b/${path}\n@@ -1 +1,2 @@\n+${line}\n`;
const files = {
  "shop/src/cart.ts": "// 会計\nexport function total(price: number): number {\n  return discount(price);\n}\nexport function discount(price: number): number {\n  return price;\n}\n",
  "shop/spec/domains/cart.domain.json": JSON.stringify({ name: "cart", description: "会計と割引", presetRules: [], templateRules: [], membership: [{ namePattern: "^(total|discount)$" }] }),
  "shop/spec/domains/later.domain.json": JSON.stringify({ name: "later", description: "まだ無い機能", presetRules: [], templateRules: [], membership: [{ namePattern: "^never$" }] }),
  "bare/src/one.ts": "export function one(): number { return 1; }\n",
  "home/projects.json": JSON.stringify({ version: 1, selected: "shop", projects: [{
    id: "shop", name: "Shop", rootPath: join(root, "shop"),
    // Without an explicit spec directory, the project can discover specs outside this fixture.
    specDirs: [join(root, "shop/spec")],
    addedAt: "2026-01-01T00:00:00.000Z",
  }] }),
  "small.diff": diffOf("src/cart.ts", "export function fee(price: number): number { return total(price); }"),
  "wide.diff": diffOf("src/cart.ts", "export function fee(price: number): number { return total(price); }") + diffOf("src/other/till.ts", "export function Open_till() { return 1; }"),
  "deep.diff": diffOf("src/cart.ts", `const x = ${deep};`),
  "bytes.diff": Buffer.from([0x66, 0xff, 0x28, 0x29, 0x0a]),
  "plans/good.json": plan(["shop"], [item("a", "shop", "cart"), item("b", "shop", "gift", { status: "new", uxCritical: true, plannedPaths: ["src/gift/**"] })],
    { layerWarnings: [{ fromItemId: "a", toItemId: "b", fromLayer: "ui", toLayer: "db", reason: "ui から db は呼べない" }] }),
  "plans/covered.json": plan(["shop"], [item("a", "shop", "cart", { ownedPathPatterns: ["^src/other/", "("] })]),
  "plans/stored.json": plan(["shop", "bank"], [item("a", "bank", "cart")], { storedForRepo: "bank" }),
  "plans/cross.json": plan(["shop", "bank"], [item("a", "shop", "cart"), item("b", "bank", "loan", { plannedPaths: ["src/other/*.ts"] })]),
  "plans/broken.json": "{",
  "plans/old.json": plan(["shop"], [], { version: "plan-v1" }),
};
for (const [name, body] of Object.entries(files)) {
  mkdirSync(dirname(join(root, name)), { recursive: true });
  writeFileSync(join(root, name), body);
}
const shop = ["--repo", "<root>/shop"];
const small = ["--diff", "<root>/small.diff"], wide = ["--diff", "<root>/wide.diff"];
const commands = [
  ["verify", ...shop, ...small], ["verify", ...shop, ...small, "--json"], ["verify", ...shop, ...wide, "-j"],
  ["verify", ...shop, "-d", "<root>/deep.diff"], ["verify", ...shop, "-d", "<root>/deep.diff", "--json"],
  ["verify", ...shop, "-d", "<root>/deep.diff", "--file", "table.json"], ["verify", ...shop, ...wide, "--file", "src/cart.ts"],
  ["verify", ...shop, "-d", "<root>/bytes.diff", "--json"], ["verify", ...shop, "-d", "<root>/none.diff"], ["verify", ...shop, "-d", "<root>/shop"],
  ["verify", "--project", "shop", ...wide], ["verify", "--project", "nobody", ...wide], ["verify", "--repo", "<root>/nowhere", ...small],
  ["verify", ...shop, ...wide, "--plan", "<root>/plans/good.json"], ["verify", ...shop, ...wide, "--json", "--plan", "<root>/plans/good.json"],
  ["verify", ...shop, ...wide, "--plan", "<root>/plans/covered.json"], ["verify", ...shop, "-d", "<root>/deep.diff", "--plan", "<root>/plans/good.json"],
  ["verify", ...shop, ...wide, "--plan", "<root>/plans/stored.json"], ["verify", ...shop, ...wide, "--plan", "<root>/plans/cross.json"],
  ["verify", "--project", "shop", ...wide, "--plan", "<root>/plans/cross.json"], ["verify", "-p", "shop", ...wide, "--plan"],
  ["verify", ...shop, ...wide, "--plan", "<root>/plans/broken.json"], ["verify", ...shop, ...wide, "--plan", "<root>/plans/old.json"],
  ["verify", ...shop, ...wide, "--plan", "<root>/plans/none.json"], ["verify", "--repo", "<root>/bare", ...small, "--plan"], ["verify", "--repo", "<root>/bare", "--plan", "--json", ...small],
  ["context", ...shop], ["context", ...shop, "--task", "割引を足す", "--json"], ["context", "--project", "shop", "-t", ""], ["context", "--repo", "<root>/bare"], ["context", "--project", "nobody"],
  ["where", ...shop], ["where", ...shop, "--task", "会計に割引を足す"], ["where", ...shop, "-t", "まだ無い機能 cart"], ["where", "-p", "shop", "-t", "会計", "--json"], ["where", "--repo", "<root>/nowhere"],
];
// A bare --plan takes the newest file, so the two saved plans need different ages.
for (const [name, age] of [["good", 1000], ["covered", 2000]]) {
  const file = join(root, "shop/.anatomia/plan", { good: "1111111111111111", covered: "2222222222222222" }[name] + ".json");
  mkdirSync(dirname(file), { recursive: true });
  writeFileSync(file, files[`plans/${name}.json`]);
  utimesSync(file, age, age);
}
const encodedRoot = JSON.stringify(root).slice(1, -1);
const hide = text => text.replaceAll(encodedRoot, "<root>").replaceAll(root, "<root>");

console.error = () => {};
const recorded = [];
for (const argv of commands) {
  try {
    const { exitCode, output: text } = await runCli(parseArgs(argv.map(word => word.replaceAll("<root>", root))));
    recorded.push({ argv, exitCode, output: hide(text) });
  } catch (error) {
    recorded.push({ argv, error: hide(error.message) });
  }
}
rmSync(root, { recursive: true, force: true });
const { "bytes.diff": bytesDiff, "home/projects.json": registry, ...texts } = files;
const bytes = JSON.stringify({ files: { ...texts, "home/projects.json": hide(registry) }, binary: { "bytes.diff": [...bytesDiff] }, recorded }) + "\n";
if (check) {
  assert.equal(readFileSync(output, "utf8"), bytes);
} else {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, bytes, { flag: hostReference ? "wx" : "w" });
}
console.log("commands", recorded.length, "runs", bytes.length, "bytes");
