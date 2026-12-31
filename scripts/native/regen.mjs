// From the repository root, after building dist/:
// node scripts/native/regen.mjs [--check]
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { references, refDirs } from "./ref.mjs";
import { javascript } from "./js.mjs";

const args = process.argv.slice(2);
if (args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: node scripts/native/regen.mjs [--check]");
}
if (process.versions.node.split(".")[0] !== "22") throw new Error("Use Node.js 22 for golden data");
const check = args.length === 1;
const root = resolve(import.meta.dirname, "../..");
process.chdir(root);
const scratch = mkdtempSync(join(tmpdir(), "anatomia-golden-"));
const tests = join(root, "native/tests");
const generated = join(scratch, "native/tests");

// Only generated files participate. Keep fixture sources, .data inputs, and
// documentation out of the write set. A removed generator must not go unnoticed.
function inventory(dir) {
  const files = new Set();
  const golden = join(dir, "golden");
  const areas = existsSync(golden)
    ? readdirSync(golden).filter(name => /^(ast|context|js|\d\d)$/.test(name)).sort().map(name => join("golden", name))
    : [];
  for (const area of [...refDirs, ...areas]) {
    const path = join(dir, area);
    if (!existsSync(path)) continue;
    const output = area.startsWith("ref-") ? /\.(golden|inc|inputs|invalid|sources)$/
      : area === "golden/08" ? /\.jsonl?$/ : /\.(tsv|json)$/;
    for (const file of readdirSync(path, { recursive: true })) {
      if (output.test(file)) files.add(join(area, file));
    }
  }
  // The Web dumper also emits one source include alongside the test data.
  const routeTable = join("..", "src/web/route_table.inc");
  if (existsSync(join(dir, routeTable))) files.add(routeTable);
  return files;
}

function compare() {
  const have = inventory(tests);
  const want = inventory(generated);
  let different = 0;
  for (const path of [...new Set([...have, ...want])].sort()) {
    const target = join(tests, path);
    if (!want.has(path)) {
      console.error("stale", path);
      ++different;
      process.exitCode = 1;
      continue;
    }
    const bytes = readFileSync(join(generated, path));
    if (have.has(path) && readFileSync(target).equals(bytes)) continue;
    ++different;
    console.log(have.has(path) ? "changed" : "missing", path);
    if (!check) {
      mkdirSync(dirname(target), { recursive: true });
      writeFileSync(target, bytes);
    }
  }
  if (check && different) process.exitCode = 1;
  const refs = [...want].filter(path => path.startsWith("ref-")).length;
  console.log(want.size, "outputs (" + refs + " reference files),", different, check ? "differences" : "differences before regeneration");
}

try {
  // Never load an operator-selected plugin or reuse a local project registry.
  for (const key of Object.keys(process.env)) {
    if (key.startsWith("ANATOMIA_")) delete process.env[key];
  }
  const env = {
    PATH: process.env.PATH, HOME: scratch, TMPDIR: scratch, LANG: "en_US.UTF-8", TZ: "UTC",
    ANATOMIA_VESTIGIUM: "0", GIT_CONFIG_GLOBAL: "/dev/null", GIT_CONFIG_NOSYSTEM: "1",
    NODE_COMPILE_CACHE: join(scratch, "compile"),
  };
  const { analysis } = await import("./analysis.mjs");
  await analysis(join(generated, "golden"));
  javascript(join(generated, "golden/js"));
  await references(root, scratch, env);
  compare();
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
