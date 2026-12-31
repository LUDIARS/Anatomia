// Every tracked file of the C++ port belongs to exactly one of spec/domains/*.domain.json.
// Run after npm run build: node scripts/native/ownership.mjs [--list]
import { execFileSync } from "node:child_process";
import { readFileSync, readdirSync } from "node:fs";
import { join, resolve } from "node:path";
import { matchesFilter } from "../../dist/domains/predicate.js";

const root = resolve(import.meta.dirname, "../..");
const folder = join(root, "spec/domains");
const domains = readdirSync(folder).filter(name => name.endsWith(".domain.json")).sort()
  .map(name => JSON.parse(readFileSync(join(folder, name), "utf8")));
const files = execFileSync("git", ["ls-files", "native", "scripts/native"], { cwd: root, encoding: "utf8" })
  .split("\n").filter(Boolean);
let wrong = 0;
for (const file of files) {
  const node = { name: "echo", sourceRange: { filePath: join(root, file) } };
  const owners = domains.filter(domain => domain.membership.some(rule => matchesFilter(node, rule, { repoRoot: root })));
  if (owners.length === 1) continue;
  ++wrong;
  if (process.argv.includes("--list")) console.log(file, owners.map(domain => domain.name).join(" ") || "(none)");
}
console.log(`${files.length} files, ${wrong} without exactly one domain`);
process.exitCode = wrong ? 1 : 0;
