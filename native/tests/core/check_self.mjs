// After npm run build, compare on the same worktree, using the default analysis options.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const binaries = process.argv.slice(2).map(path => resolve(path));
assert(binaries.length, "pass the native anatomia_test_core_analyze binaries");
const root = fileURLToPath(new URL("../../../", import.meta.url));
const temp = mkdtempSync(join(tmpdir(), "anatomia-self-"));
try {
  process.chdir(root);
  for (const key of Object.keys(process.env)) {
    if (key.startsWith("ANATOMIA_")) delete process.env[key];
  }
  Object.assign(process.env, { HOME: temp, ANATOMIA_HOME: temp, ANATOMIA_VESTIGIUM: "0",
    GIT_CONFIG_NOSYSTEM: "1", GIT_CONFIG_GLOBAL: "/dev/null" });
  const { analyze } = await import("../../../dist/core.js");
  const ctx = await analyze(".");
  assert.deepEqual(ctx.skipped, []);
  assert(ctx.files.some(file => file.path === "src/core.ts"));
  assert(ctx.files.some(file => file.path === "native/src/core/analyze.cpp"));
  assert(ctx.domains.length && ctx.specClauses.length && ctx.links.length);
  const bytes = JSON.stringify({ ...ctx, graph: ctx.graph.raw },
    (_, value) => value instanceof Map || value instanceof Set ? [...value] : value);
  console.log("Node", ctx.files.length, "files,", ctx.functions.length, "functions,",
    ctx.graph.raw.nodes.size, "nodes,", ctx.graph.raw.edges.length, "edges,",
    ctx.domains.length, "domains,", ctx.specClauses.length, "clauses,", ctx.links.length,
    "links,", Buffer.byteLength(bytes), "bytes");
  const oracle = join(temp, "context.json");
  writeFileSync(oracle, bytes, { flag: "wx" });
  for (const binary of binaries) {
    execFileSync(binary, [], { cwd: root, stdio: "inherit",
      env: { ...process.env, ANATOMIA_CORE_SELF_ORACLE: oracle } });
  }
} finally {
  rmSync(temp, { recursive: true, force: true });
}
